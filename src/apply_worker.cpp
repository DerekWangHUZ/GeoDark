#include "apply_protocol.h"
#include "image_store.h"

#include <windows.h>
#include <shobjidl_core.h>
#include <wrl/client.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.System.UserProfile.h>
#include <winrt/base.h>

#include <cstdint>
#include <string>
#include <vector>

namespace {

using Microsoft::WRL::ComPtr;
using geodark::ApplyCode;

bool read_message(HANDLE input, std::vector<std::uint8_t>& bytes) {
    if (!input || input == INVALID_HANDLE_VALUE) return false;
    bytes.clear();
    std::uint8_t buffer[4096];
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(input, buffer, sizeof(buffer), &read, nullptr))
            return GetLastError() == ERROR_BROKEN_PIPE;
        if (read == 0) return true;
        if (bytes.size() + read > 64 * 1024) return false;
        bytes.insert(bytes.end(), buffer, buffer + read);
    }
}

bool write_message(HANDLE output, const std::vector<std::uint8_t>& bytes) {
    if (!output || output == INVALID_HANDLE_VALUE) return false;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const DWORD amount = static_cast<DWORD>(bytes.size() - offset);
        DWORD written = 0;
        if (!WriteFile(output, bytes.data() + offset, amount, &written, nullptr) || written == 0)
            return false;
        offset += written;
    }
    return true;
}

ApplyCode validate_target(const geodark::ApplyTarget& target) {
    if (!target.wanted) return ApplyCode::NotRequested;
    const DWORD attributes = GetFileAttributesW(target.path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY))
        return ApplyCode::MissingFile;
    std::wstring error;
    return geodark::validate_background_image(target.path, nullptr, error)
        ? ApplyCode::Ok : ApplyCode::InvalidImage;
}

bool access_denied(HRESULT result) {
    return result == E_ACCESSDENIED || result == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED) ||
        result == HRESULT_FROM_WIN32(ERROR_CANCELLED);
}

ApplyCode set_desktop_wallpaper(const std::wstring& path) {
    ComPtr<IDesktopWallpaper> desktop;
    HRESULT result = CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL,
                                      IID_PPV_ARGS(&desktop));
    if (FAILED(result))
        return access_denied(result) ? ApplyCode::AccessDenied : ApplyCode::SystemFailure;
    // nullptr targets the whole desktop. Existing wallpaper fit/tile settings are
    // owned by Windows and intentionally left untouched.
    result = desktop->SetWallpaper(nullptr, path.c_str());
    if (SUCCEEDED(result)) return ApplyCode::Ok;
    return access_denied(result) ? ApplyCode::AccessDenied : ApplyCode::SystemFailure;
}

ApplyCode set_lock_screen(const std::wstring& path) {
    try {
        using namespace winrt::Windows::Storage;
        using namespace winrt::Windows::System::UserProfile;
        const auto file = StorageFile::GetFileFromPathAsync(path).get();
        LockScreen::SetImageFileAsync(file).get();
        return ApplyCode::Ok;
    } catch (const winrt::hresult_error& exception) {
        const HRESULT result = exception.code();
        return access_denied(result) ? ApplyCode::AccessDenied : ApplyCode::SystemFailure;
    } catch (...) {
        return ApplyCode::SystemFailure;
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR command, int) {
    unsigned long long job_handle_value = 0;
    unsigned long long result_handle_value = 0;
    if (!command ||
        swscanf_s(command, L" %llx %llx", &job_handle_value, &result_handle_value) != 2)
        return 2;
    const HANDLE job_handle = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(job_handle_value));
    const HANDLE result_handle =
        reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(result_handle_value));
    std::vector<std::uint8_t> request;
    geodark::ApplyJob job;
    if (!read_message(job_handle, request)) return 5;
    if (!geodark::decode_apply_job(request.data(), request.size(), job)) return 6;

    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
    } catch (...) {
        return 3;
    }

    geodark::ApplyResult result;
    result.wallpaper = validate_target(job.wallpaper);
    if (result.wallpaper == ApplyCode::Ok)
        result.wallpaper = set_desktop_wallpaper(job.wallpaper.path);

    result.lockscreen = validate_target(job.lockscreen);
    if (result.lockscreen == ApplyCode::Ok)
        result.lockscreen = set_lock_screen(job.lockscreen.path);

    std::vector<std::uint8_t> response;
    if (!geodark::encode_apply_result(job.id, result, response) ||
        !write_message(result_handle, response)) return 4;
    return 0;
}
