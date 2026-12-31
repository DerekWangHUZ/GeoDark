#include "image_store.h"

#include <windows.h>
#include <bcrypt.h>
#include <knownfolders.h>
#include <shlobj.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

namespace geodark {
namespace {

using Microsoft::WRL::ComPtr;

constexpr ULONGLONG io_buffer_size = 64 * 1024;
constexpr ULONGLONG stale_temporary_seconds = 24 * 60 * 60;

std::wstring lower_extension(const std::wstring& path) {
    const auto dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos) return {};
    std::wstring extension = path.substr(dot);
    for (auto& ch : extension) ch = static_cast<wchar_t>(std::towlower(ch));
    if (extension == L".jpeg") extension = L".jpg";
    return extension;
}

bool is_supported_extension(const std::wstring& extension) {
    return extension == L".jpg" || extension == L".png" || extension == L".bmp";
}

std::wstring hresult_text(const wchar_t* action, HRESULT code) {
    wchar_t buffer[96];
    swprintf_s(buffer, L"%s（HRESULT 0x%08X）", action, static_cast<unsigned>(code));
    return buffer;
}

struct ComScope {
    HRESULT result = E_FAIL;
    ComScope() { result = CoInitializeEx(nullptr, COINIT_MULTITHREADED); }
    ~ComScope() {
        if (result == S_OK || result == S_FALSE) CoUninitialize();
    }
    bool available() const { return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE; }
};

std::wstring to_hex(const std::uint8_t* bytes, std::size_t size) {
    static constexpr wchar_t digits[] = L"0123456789abcdef";
    std::wstring text(size * 2, L'0');
    for (std::size_t index = 0; index < size; ++index) {
        text[index * 2] = digits[bytes[index] >> 4];
        text[index * 2 + 1] = digits[bytes[index] & 0x0F];
    }
    return text;
}

bool hash_file(const std::wstring& path, std::wstring& digest, std::wstring& error) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                              OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = L"无法读取所选图片，请确认文件仍然存在且可访问。";
        return false;
    }
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<std::uint8_t> hash_object;
    std::vector<std::uint8_t> buffer(static_cast<std::size_t>(io_buffer_size));
    bool success = false;
    do {
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) break;
        DWORD object_length = 0;
        DWORD hash_length = 0;
        DWORD copied = 0;
        if (BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
                              reinterpret_cast<PUCHAR>(&object_length),
                              sizeof(object_length), &copied, 0) < 0 ||
            BCryptGetProperty(algorithm, BCRYPT_HASH_LENGTH,
                              reinterpret_cast<PUCHAR>(&hash_length),
                              sizeof(hash_length), &copied, 0) < 0 ||
            hash_length == 0 || hash_length > 128) break;
        hash_object.resize(object_length);
        std::vector<std::uint8_t> hash_value(hash_length);
        if (BCryptCreateHash(algorithm, &hash, hash_object.data(), object_length,
                             nullptr, 0, 0) < 0) break;
        bool read_ok = true;
        for (;;) {
            DWORD read = 0;
            if (!ReadFile(file, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr)) {
                read_ok = false;
                break;
            }
            if (read == 0) break;
            if (BCryptHashData(hash, buffer.data(), read, 0) < 0) {
                read_ok = false;
                break;
            }
        }
        if (!read_ok || BCryptFinishHash(hash, hash_value.data(), hash_length, 0) < 0) break;
        digest = to_hex(hash_value.data(), hash_value.size());
        success = true;
    } while (false);
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    CloseHandle(file);
    if (!success) error = L"无法校验所选图片的内容。";
    return success;
}

bool ensure_store_directory(std::wstring& directory, std::wstring& error) {
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &local)) ||
        !local) {
        error = L"无法定位当前用户的本地数据目录。";
        return false;
    }
    std::wstring root(local);
    CoTaskMemFree(local);
    directory = root + L"\\GeoDark\\Backgrounds";
    std::wstring first = root + L"\\GeoDark";
    if (!CreateDirectoryW(first.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        error = L"无法创建 GeoDark 图片存储目录。";
        return false;
    }
    if (!CreateDirectoryW(directory.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        error = L"无法创建 GeoDark 图片存储目录。";
        return false;
    }
    return true;
}

bool same_hash(const std::wstring& left, const std::wstring& right) {
    return left.size() == right.size() &&
        CompareStringOrdinal(left.c_str(), static_cast<int>(left.size()),
                             right.c_str(), static_cast<int>(right.size()), TRUE) == CSTR_EQUAL;
}

} // namespace

bool validate_background_image(const std::wstring& path, std::wstring* normalized_extension,
                               std::wstring& error) {
    const std::wstring extension = lower_extension(path);
    if (!is_supported_extension(extension)) {
        error = L"仅支持静态 JPEG、PNG 或 BMP 图片。";
        return false;
    }
    ComScope com;
    if (!com.available()) {
        error = L"无法初始化 Windows 图片组件。";
        return false;
    }
    ComPtr<IWICImagingFactory> factory;
    HRESULT result = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&factory));
    if (FAILED(result)) {
        error = hresult_text(L"无法初始化 Windows 图片组件", result);
        return false;
    }
    ComPtr<IWICBitmapDecoder> decoder;
    result = factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                 WICDecodeMetadataCacheOnLoad, &decoder);
    if (FAILED(result)) {
        error = L"图片已损坏、无法读取，或不是受支持的静态 JPEG、PNG、BMP 文件。";
        return false;
    }
    GUID container{};
    UINT frames = 0;
    if (FAILED(decoder->GetContainerFormat(&container)) ||
        FAILED(decoder->GetFrameCount(&frames)) || frames != 1) {
        error = L"图片不是单帧静态图片，或文件结构不完整。";
        return false;
    }
    std::wstring canonical;
    if (container == GUID_ContainerFormatJpeg) canonical = L".jpg";
    else if (container == GUID_ContainerFormatPng) canonical = L".png";
    else if (container == GUID_ContainerFormatBmp) canonical = L".bmp";
    else {
        error = L"图片编码不在支持范围内，请使用静态 JPEG、PNG 或 BMP。";
        return false;
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT width = 0;
    UINT height = 0;
    if (FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) ||
        width == 0 || height == 0) {
        error = L"图片尺寸无效，无法用作背景。";
        return false;
    }
    if (normalized_extension) *normalized_extension = canonical;
    error.clear();
    return true;
}

bool import_background_image(const std::wstring& source, std::wstring& managed_path,
                             std::wstring& error) {
    managed_path.clear();
    std::wstring extension;
    if (!validate_background_image(source, &extension, error)) return false;
    std::wstring digest;
    if (!hash_file(source, digest, error)) return false;
    std::wstring directory;
    if (!ensure_store_directory(directory, error)) return false;
    const std::wstring destination = directory + L"\\" + digest + extension;
    if (GetFileAttributesW(destination.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::wstring existing_extension;
        std::wstring existing_digest;
        if (validate_background_image(destination, &existing_extension, error) &&
            hash_file(destination, existing_digest, error) &&
            same_hash(digest, existing_digest)) {
            managed_path = destination;
            error.clear();
            return true;
        }
    }
    wchar_t suffix[64];
    swprintf_s(suffix, L".tmp-%lu-%llu", GetCurrentProcessId(),
               static_cast<unsigned long long>(GetTickCount64()));
    const std::wstring temporary = directory + L"\\" + digest + suffix + extension;
    if (!CopyFileW(source.c_str(), temporary.c_str(), FALSE)) {
        error = L"无法复制所选图片到 GeoDark 数据目录，请检查磁盘空间和文件权限。";
        DeleteFileW(temporary.c_str());
        return false;
    }
    std::wstring copied_digest;
    std::wstring copied_extension;
    if (!hash_file(temporary, copied_digest, error) ||
        !same_hash(digest, copied_digest) ||
        !validate_background_image(temporary, &copied_extension, error) ||
        copied_extension != extension) {
        if (error.empty()) error = L"图片复制后校验不一致，已取消导入。";
        DeleteFileW(temporary.c_str());
        return false;
    }
    if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        if (GetLastError() == ERROR_ACCESS_DENIED &&
            GetFileAttributesW(destination.c_str()) != INVALID_FILE_ATTRIBUTES &&
            validate_background_image(destination, nullptr, error)) {
            DeleteFileW(temporary.c_str());
            managed_path = destination;
            return true;
        }
        error = L"无法将导入的图片保存到 GeoDark 数据目录。";
        DeleteFileW(temporary.c_str());
        return false;
    }
    managed_path = destination;
    error.clear();
    return true;
}

void prune_background_store(const Config& config) {
    std::wstring directory;
    std::wstring ignored;
    if (!ensure_store_directory(directory, ignored)) return;
    auto basename = [](const std::wstring& path) {
        const auto slash = path.find_last_of(L"\\/");
        return slash == std::wstring::npos ? path : path.substr(slash + 1);
    };
    const std::wstring day = basename(config.wallpaper_day_path);
    const std::wstring night = basename(config.wallpaper_night_path);
    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileW((directory + L"\\*").c_str(), &data);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::wstring name(data.cFileName);
        if (name == day || name == night) continue;
        LARGE_INTEGER written{};
        written.LowPart = data.ftLastWriteTime.dwLowDateTime;
        written.HighPart = data.ftLastWriteTime.dwHighDateTime;
        FILETIME now_file{};
        GetSystemTimeAsFileTime(&now_file);
        ULARGE_INTEGER now_ticks{};
        now_ticks.LowPart = now_file.dwLowDateTime;
        now_ticks.HighPart = now_file.dwHighDateTime;
        const ULONGLONG age_seconds = now_ticks.QuadPart > static_cast<ULONGLONG>(written.QuadPart)
            ? (now_ticks.QuadPart - static_cast<ULONGLONG>(written.QuadPart)) / 10000000ULL : 0;
        if (age_seconds >= stale_temporary_seconds)
            DeleteFileW((directory + L"\\" + name).c_str());
    } while (FindNextFileW(search, &data));
    FindClose(search);
}

} // namespace geodark
