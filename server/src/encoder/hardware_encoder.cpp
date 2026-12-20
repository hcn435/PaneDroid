#define NOMINMAX
#include <windows.h>
#include <codecapi.h>
#include <strmif.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <wrl/client.h>

#include "hardware_encoder.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <thread>

using Microsoft::WRL::ComPtr;

namespace extdisplay {
namespace {
void check(HRESULT code, const char* operation) {
    if (FAILED(code)) {
        std::ostringstream error;
        error << operation << ": 0x" << std::hex << code;
        throw std::runtime_error(error.str());
    }
}

void validateMode(const EncoderMode& mode) {
    if (mode.width < 2 || mode.width > 1920 || mode.width % 2 || mode.height < 2 || mode.height > 1080 || mode.height % 2
            || (mode.fps != 30 && mode.fps != 60) || mode.bitrate < 100'000 || mode.bitrate > 50'000'000) {
        throw std::invalid_argument("Unsupported encoder mode");
    }
}

HRESULT setCodecValue(ICodecAPI& api, const GUID& key, ULONG value) {
    VARIANT option{};
    option.vt = VT_UI4;
    option.ulVal = value;
    return api.SetValue(&key, &option);
}

struct Candidates {
    IMFActivate** values = nullptr;
    UINT32 count = 0;
    ~Candidates() {
        for (UINT32 index = 0; index < count; ++index) values[index]->Release();
        CoTaskMemFree(values);
    }
};

struct MediaFoundation {
    MediaFoundation() {
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "CoInitializeEx");
        const HRESULT result = MFStartup(MF_VERSION);
        if (FAILED(result)) {
            CoUninitialize();
            check(result, "MFStartup");
        }
    }
    ~MediaFoundation() { MFShutdown(); CoUninitialize(); }
};

std::string wideToUtf8(const wchar_t* text) {
    if (!text) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string result(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
    return result;
}

void releaseSampleBuffers(IMFSample& sample, IMFMediaBuffer* owned) {
    if (owned) return;
    DWORD count = 0;
    if (FAILED(sample.GetBufferCount(&count))) return;
    for (DWORD index = 0; index < count; ++index) {
        ComPtr<IMFMediaBuffer> buffer;
        if (SUCCEEDED(sample.GetBufferByIndex(index, &buffer)) && buffer) buffer->SetCurrentLength(0);
    }
}
} // namespace

struct HardwareEncoder::Impl {
    EncoderMode mode;
    MediaFoundation foundation;
    ComPtr<IMFTransform> encoder;
    ComPtr<IMFMediaEventGenerator> events;
    ComPtr<ICodecAPI> codec;
    std::string name;
    DWORD inputId = 0;
    DWORD outputId = 0;
    std::vector<EncodedFrame> ready;
    std::uint64_t expected = 0;
    bool finished = false;
    bool needInput = false;

    ComPtr<IMFMediaType> videoType(GUID subtype) const {
        ComPtr<IMFMediaType> type;
        check(MFCreateMediaType(&type), "Create media type");
        check(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Set video type");
        check(type->SetGUID(MF_MT_SUBTYPE, subtype), "Set subtype");
        check(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, mode.width, mode.height), "Set frame size");
        check(MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, mode.fps, 1), "Set frame rate");
        check(MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1), "Set aspect ratio");
        check(type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive), "Set progressive scan");
        return type;
    }

    explicit Impl(EncoderMode requested) : mode(requested) {
        validateMode(mode);
        const MFT_REGISTER_TYPE_INFO nv12{MFMediaType_Video, MFVideoFormat_NV12};
        const MFT_REGISTER_TYPE_INFO h264{MFMediaType_Video, MFVideoFormat_H264};
        Candidates candidates;
        check(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER,
            &nv12, &h264, &candidates.values, &candidates.count), "Enumerate hardware encoders");
        if (candidates.count == 0) throw std::runtime_error("No hardware H.264 encoder is registered");
        std::string failures;
        for (UINT32 index = 0; index < candidates.count; ++index) {
            auto& candidate = *candidates.values[index];
            wchar_t* friendly = nullptr;
            std::string candidateName;
            if (SUCCEEDED(candidate.GetAllocatedString(MFT_FRIENDLY_NAME_Attribute, &friendly, nullptr))) {
                candidateName = wideToUtf8(friendly);
                CoTaskMemFree(friendly);
            }
            try {
                ComPtr<IMFTransform> transform;
                check(candidate.ActivateObject(IID_PPV_ARGS(&transform)), "Activate hardware encoder");
                ComPtr<IMFAttributes> attributes;
                check(transform->GetAttributes(&attributes), "Read encoder attributes");
                wchar_t* hardwareUrl = nullptr;
                if (FAILED(attributes->GetAllocatedString(MFT_ENUM_HARDWARE_URL_Attribute, &hardwareUrl, nullptr))) {
                    throw std::runtime_error("Candidate is not a hardware encoder");
                }
                CoTaskMemFree(hardwareUrl);
                check(attributes->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE), "Unlock asynchronous encoder");
                ComPtr<IMFMediaEventGenerator> generator;
                check(transform.As(&generator), "Query encoder events");
                ComPtr<ICodecAPI> controls;
                check(transform.As(&controls), "Query hardware codec controls");
                // B-frames and latency are quality settings; their absence must not prevent streaming.
                setCodecValue(*controls.Get(), CODECAPI_AVEncMPVDefaultBPictureCount, 0);
                setCodecValue(*controls.Get(), CODECAPI_AVEncMPVGOPSize, mode.fps);
                VARIANT lowLatency{};
                lowLatency.vt = VT_BOOL;
                lowLatency.boolVal = VARIANT_TRUE;
                controls->SetValue(&CODECAPI_AVLowLatencyMode, &lowLatency);

                DWORD inId = 0;
                DWORD outId = 0;
                const HRESULT ids = transform->GetStreamIDs(1, &inId, 1, &outId);
                if (ids != E_NOTIMPL) check(ids, "Get encoder stream IDs");
                auto avc = videoType(MFVideoFormat_H264);
                check(avc->SetUINT32(MF_MT_AVG_BITRATE, mode.bitrate), "Set AVC bitrate");
                check(avc->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Base), "Set baseline profile");
                check(transform->SetOutputType(outId, avc.Get(), 0), "Set AVC media type");
                auto input = videoType(MFVideoFormat_NV12);
                check(transform->SetInputType(inId, input.Get(), 0), "Set NV12 media type");
                check(transform->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0), "Begin encoder stream");
                check(transform->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0), "Start encoder stream");
                encoder = transform;
                events = generator;
                codec = controls;
                name = candidateName;
                inputId = inId;
                outputId = outId;
                return;
            } catch (const std::exception& failure) {
                if (!failures.empty()) failures += "; ";
                failures += candidateName.empty() ? "unnamed candidate" : candidateName;
                failures += ": ";
                failures += failure.what();
            }
        }
        throw std::runtime_error("No hardware H.264 encoder could be started: " + failures);
    }

    EncodedFrame takeOutput() {
        MFT_OUTPUT_STREAM_INFO info{};
        check(encoder->GetOutputStreamInfo(outputId, &info), "Get output allocation requirements");
        ComPtr<IMFSample> sample;
        ComPtr<IMFMediaBuffer> ownedBuffer;
        if (!(info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))) {
            check(MFCreateMemoryBuffer(info.cbSize, &ownedBuffer), "Allocate AVC output buffer");
            check(MFCreateSample(&sample), "Allocate AVC sample");
            check(sample->AddBuffer(ownedBuffer.Get()), "Attach AVC output buffer");
        }
        MFT_OUTPUT_DATA_BUFFER data{};
        data.dwStreamID = outputId;
        data.pSample = sample.Get();
        DWORD status = 0;
        auto result = encoder->ProcessOutput(0, 1, &data, &status);
        if (data.pSample != sample.Get()) sample.Attach(data.pSample);
        if (data.pEvents) {
            ComPtr<IMFCollection> extraEvents;
            extraEvents.Attach(data.pEvents);
        }
        if (result == MF_E_TRANSFORM_STREAM_CHANGE) {
            ComPtr<IMFMediaType> format;
            check(encoder->GetOutputAvailableType(outputId, 0, &format), "Get updated AVC output format");
            GUID subtype{};
            check(format->GetGUID(MF_MT_SUBTYPE, &subtype), "Get updated codec subtype");
            if (subtype != MFVideoFormat_H264) throw std::runtime_error("Unexpected updated output codec");
            check(encoder->SetOutputType(outputId, format.Get(), 0), "Select updated AVC output format");
            return {};
        }
        if (result == MF_E_TRANSFORM_NEED_MORE_INPUT) return {};
        check(result, "Read encoded sample");
        if (!sample) throw std::runtime_error("Missing AVC output sample");
        LONGLONG time = 0;
        // Reading the time back also proves the sample carries the timestamp we submitted.
        check(sample->GetSampleTime(&time), "Read encoded sample time");
        ComPtr<IMFMediaBuffer> buffer;
        check(sample->ConvertToContiguousBuffer(&buffer), "Get contiguous AVC buffer");
        BYTE* bytes = nullptr;
        DWORD size = 0;
        check(buffer->Lock(&bytes, nullptr, &size), "Lock AVC bytes");
        EncodedFrame frame;
        try {
            frame.unit = normalizeAvc(bytes, size);
        } catch (...) {
            buffer->Unlock();
            throw;
        }
        check(buffer->Unlock(), "Unlock AVC bytes");
        (void)time;
        // Deriving the index back from the sample time loses precision because the MFT stores
        // time in 100 ns units; take the sequence number directly instead.
        frame.index = expected;
        if (frame.index > std::numeric_limits<std::uint64_t>::max() - 1) {
            throw std::runtime_error("Encoded output did not preserve input order");
        }
        ++expected;
        releaseSampleBuffers(*sample.Get(), ownedBuffer.Get());
        return frame;
    }

    void pump() {
        for (;;) {
            ComPtr<IMFMediaEvent> event;
            const HRESULT result = events->GetEvent(MF_EVENT_FLAG_NO_WAIT, &event);
            if (result == MF_E_NO_EVENTS_AVAILABLE) return;
            check(result, "Get hardware encoder event");
            HRESULT eventStatus = S_OK;
            check(event->GetStatus(&eventStatus), "Get encoder event status");
            check(eventStatus, "Hardware encoder event");
            MediaEventType type = MEUnknown;
            check(event->GetType(&type), "Get hardware encoder event type");
            if (type == METransformNeedInput) {
                needInput = true;
            } else if (type == METransformHaveOutput) {
                auto frame = takeOutput();
                if (!frame.unit.annexB.empty()) ready.push_back(std::move(frame));
            } else if (type == METransformDrainComplete) {
                finished = true;
            }
        }
    }

    void waitFor(bool& flag, const char* failure) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!flag && std::chrono::steady_clock::now() < deadline) {
            pump();
            if (!flag) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (!flag) throw std::runtime_error(failure);
    }
};

HardwareEncoder::HardwareEncoder(EncoderMode mode) : impl_(std::make_unique<Impl>(mode)) {}
HardwareEncoder::~HardwareEncoder() {
    if (impl_ && impl_->encoder) {
        impl_->encoder->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
    }
}

const EncoderMode& HardwareEncoder::mode() const { return impl_->mode; }
const std::string& HardwareEncoder::name() const { return impl_->name; }

bool HardwareEncoder::inputReady() {
    impl_->pump();
    return impl_->needInput;
}

void HardwareEncoder::submit(const std::uint8_t* nv12, std::size_t bytes, std::uint64_t index) {
    const auto expectedBytes = static_cast<std::size_t>(impl_->mode.width) * impl_->mode.height * 3 / 2;
    if (!nv12 || bytes != expectedBytes) throw std::invalid_argument("Incorrect NV12 input size");
    if (impl_->finished) throw std::logic_error("Encoder already finished");
    auto& impl = *impl_;
    const auto duration = 10'000'000ull / impl.mode.fps;
    const LONGLONG time = static_cast<LONGLONG>(index * 10'000'000ull / impl.mode.fps);
    // Match the asynchronous MFT contract: one input sample outstanding at a time.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!impl.needInput) {
        impl.pump();
        if (impl.needInput) break;
        if (impl.finished) throw std::runtime_error("Encoder ended before accepting input");
        if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("Hardware encoder did not request input");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    impl.needInput = false;
    ComPtr<IMFMediaBuffer> buffer;
    check(MFCreateMemoryBuffer(static_cast<DWORD>(expectedBytes), &buffer), "Allocate NV12 frame");
    BYTE* pixels = nullptr;
    check(buffer->Lock(&pixels, nullptr, nullptr), "Lock NV12 frame");
    std::copy(nv12, nv12 + expectedBytes, pixels);
    check(buffer->Unlock(), "Unlock NV12 frame");
    check(buffer->SetCurrentLength(static_cast<DWORD>(expectedBytes)), "Set NV12 length");
    ComPtr<IMFSample> sample;
    check(MFCreateSample(&sample), "Create NV12 sample");
    check(sample->AddBuffer(buffer.Get()), "Add NV12 buffer");
    check(sample->SetSampleTime(time), "Set frame timestamp");
    check(sample->SetSampleDuration(static_cast<LONGLONG>(duration)), "Set frame duration");
    check(impl.encoder->ProcessInput(impl.inputId, sample.Get(), 0), "Submit NV12 sample");
}

void HardwareEncoder::requestKeyframe() {
    // The control applies to the next submitted frame, so it must be set for every request.
    setCodecValue(*impl_->codec.Get(), CODECAPI_AVEncVideoForceKeyFrame, 1);
}

std::vector<EncodedFrame> HardwareEncoder::drain() {
    impl_->pump();
    std::vector<EncodedFrame> frames;
    frames.swap(impl_->ready);
    return frames;
}

std::vector<EncodedFrame> HardwareEncoder::finish() {
    auto& impl = *impl_;
    if (!impl.finished) {
        check(impl.encoder->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, impl.inputId), "End encoder input");
        check(impl.encoder->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0), "Drain encoder");
        impl.waitFor(impl.finished, "Hardware encoder drain timed out");
    }
    return drain();
}
} // namespace extdisplay
