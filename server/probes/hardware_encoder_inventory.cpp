#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>

#include <iostream>

int wmain() {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(result)) {
        std::wcerr << L"CoInitializeEx failed: 0x" << std::hex << result << L'\n';
        return 1;
    }

    result = MFStartup(MF_VERSION);
    if (FAILED(result)) {
        std::wcerr << L"MFStartup failed: 0x" << std::hex << result << L'\n';
        CoUninitialize();
        return 1;
    }

    const MFT_REGISTER_TYPE_INFO input{MFMediaType_Video, MFVideoFormat_NV12};
    const MFT_REGISTER_TYPE_INFO output{MFMediaType_Video, MFVideoFormat_H264};
    IMFActivate** candidates = nullptr;
    UINT32 count = 0;
    result = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,
                       MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER,
                       &input, &output, &candidates, &count);
    if (FAILED(result)) {
        std::wcerr << L"MFTEnumEx failed: 0x" << std::hex << result << L'\n';
    } else {
        std::wcout << L"NV12 to H.264 hardware MFT candidates: " << count << L'\n';
        for (UINT32 index = 0; index < count; ++index) {
            wchar_t* name = nullptr;
            const HRESULT nameResult = candidates[index]->GetAllocatedString(
                MFT_FRIENDLY_NAME_Attribute, &name, nullptr);
            wchar_t* hardwareUrl = nullptr;
            const HRESULT urlResult = candidates[index]->GetAllocatedString(
                MFT_ENUM_HARDWARE_URL_Attribute, &hardwareUrl, nullptr);
            std::wcout << L"  " << (SUCCEEDED(nameResult) ? name : L"(unnamed)")
                       << L" | " << (SUCCEEDED(urlResult) ? hardwareUrl : L"(no hardware URL)")
                       << L'\n';
            CoTaskMemFree(hardwareUrl);
            CoTaskMemFree(name);
            candidates[index]->Release();
        }
    }
    CoTaskMemFree(candidates);
    MFShutdown();
    CoUninitialize();
    if (FAILED(result)) {
        return 1;
    }
    return count == 0 ? 2 : 0;
}
