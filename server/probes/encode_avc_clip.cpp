#include <windows.h>
#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mftransform.h>
#include <wrl/client.h>

#include <algorithm>
#include <iostream>

using Microsoft::WRL::ComPtr;

namespace {
constexpr UINT32 width = 1920;
constexpr UINT32 height = 1080;
constexpr UINT32 framesPerSecond = 30;
constexpr UINT32 frameCount = 120;
constexpr DWORD bufferBytes = width * height * 3 / 2;
constexpr LONGLONG unitsPerSecond = 10'000'000;

struct Failure {
    const char* operation;
    HRESULT result;
};

void check(HRESULT result, const char* operation) {
    if (FAILED(result)) {
        throw Failure{operation, result};
    }
}

ComPtr<IMFMediaType> videoType(GUID subtype) {
    ComPtr<IMFMediaType> type;
    check(MFCreateMediaType(&type), "Create media type");
    check(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video), "Set video type");
    check(type->SetGUID(MF_MT_SUBTYPE, subtype), "Set codec subtype");
    check(MFSetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, width, height), "Set frame size");
    check(MFSetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, framesPerSecond, 1), "Set frame rate");
    check(MFSetAttributeRatio(type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1), "Set pixel aspect ratio");
    check(type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive), "Set progressive scan");
    return type;
}

void writeFrame(IMFSinkWriter& writer, DWORD stream, UINT32 index) {
    ComPtr<IMFMediaBuffer> buffer;
    check(MFCreateMemoryBuffer(bufferBytes, &buffer), "Allocate NV12 buffer");
    BYTE* pixels = nullptr;
    check(buffer->Lock(&pixels, nullptr, nullptr), "Lock NV12 buffer");
    std::fill_n(pixels, width * height, index < frameCount / 2 ? BYTE{32} : BYTE{200});
    std::fill_n(pixels + width * height, width * height / 2, BYTE{128});
    check(buffer->Unlock(), "Unlock NV12 buffer");
    check(buffer->SetCurrentLength(bufferBytes), "Set NV12 buffer length");

    ComPtr<IMFSample> sample;
    check(MFCreateSample(&sample), "Create sample");
    check(sample->AddBuffer(buffer.Get()), "Attach NV12 buffer");
    const auto time = index * unitsPerSecond / framesPerSecond;
    const auto nextTime = (index + 1) * unitsPerSecond / framesPerSecond;
    check(sample->SetSampleTime(time), "Set presentation time");
    check(sample->SetSampleDuration(nextTime - time), "Set sample duration");
    check(writer.WriteSample(stream, sample.Get()), "Encode sample");
}

void requireHardware(IMFSinkWriter& writer, DWORD stream) {
    ComPtr<IMFSinkWriterEx> extendedWriter;
    check(writer.QueryInterface(IID_PPV_ARGS(&extendedWriter)), "Query extended sink writer");
    for (DWORD index = 0;; ++index) {
        GUID category = GUID_NULL;
        ComPtr<IMFTransform> transform;
        const HRESULT result = extendedWriter->GetTransformForStream(stream, index, &category, &transform);
        if (result == MF_E_INVALIDINDEX) {
            break;
        }
        check(result, "Inspect sink writer transform");
        if (category != MFT_CATEGORY_VIDEO_ENCODER) {
            continue;
        }
        ComPtr<IMFAttributes> attributes;
        check(transform->GetAttributes(&attributes), "Read encoder attributes");
        wchar_t* hardwareUrl = nullptr;
        check(attributes->GetAllocatedString(MFT_ENUM_HARDWARE_URL_Attribute, &hardwareUrl, nullptr),
              "Require hardware encoder URL attribute");
        std::wcout << L"Hardware encoder URL: " << hardwareUrl << L'\n';
        CoTaskMemFree(hardwareUrl);
        return;
    }
    throw Failure{"Find video encoder transform", E_FAIL};
}

void encode(const wchar_t* outputPath) {
    ComPtr<IMFAttributes> attributes;
    check(MFCreateAttributes(&attributes, 2), "Create sink writer attributes");
    check(attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE), "Enable hardware transforms");
    check(attributes->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE), "Disable sink writer throttling");
    ComPtr<IMFSinkWriter> writer;
    check(MFCreateSinkWriterFromURL(outputPath, nullptr, attributes.Get(), &writer), "Create MP4 sink writer");
    auto outputType = videoType(MFVideoFormat_H264);
    check(outputType->SetUINT32(MF_MT_AVG_BITRATE, 10'000'000), "Set target bitrate");
    check(outputType->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Base), "Set AVC baseline profile");
    DWORD stream = 0;
    check(writer->AddStream(outputType.Get(), &stream), "Add AVC stream");
    auto inputType = videoType(MFVideoFormat_NV12);
    check(writer->SetInputMediaType(stream, inputType.Get(), nullptr), "Set NV12 input");
    check(writer->BeginWriting(), "Start hardware encode");
    requireHardware(*writer.Get(), stream);
    for (UINT32 index = 0; index < frameCount; ++index) {
        writeFrame(*writer.Get(), stream, index);
    }
    check(writer->Finalize(), "Finalize MP4");
    std::wcout << L"Encoded " << frameCount << L" inputs at " << width << L'x' << height
               << L'@' << framesPerSecond << L" to " << outputPath << L'\n';
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        std::wcerr << L"Usage: encode_avc_clip OUTPUT.mp4\n";
        return 2;
    }
    const HRESULT coResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(coResult)) {
        std::cerr << "CoInitializeEx: 0x" << std::hex << coResult << '\n';
        return 1;
    }
    const HRESULT mfResult = MFStartup(MF_VERSION);
    int status = 1;
    try {
        check(mfResult, "Start Media Foundation");
        encode(argv[1]);
        status = 0;
    } catch (const Failure& error) {
        std::cerr << error.operation << ": 0x" << std::hex << error.result << '\n';
    }
    if (SUCCEEDED(mfResult)) {
        MFShutdown();
    }
    CoUninitialize();
    return status;
}
