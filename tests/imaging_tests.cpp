#include "image_store.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

std::vector<std::uint8_t> tiny_bmp() {
    constexpr std::uint32_t pixel_bytes = 4 * 2 * 3;
    std::vector<std::uint8_t> bytes(54 + pixel_bytes, 0);
    bytes[0] = 'B';
    bytes[1] = 'M';
    const std::uint32_t file_size = static_cast<std::uint32_t>(bytes.size());
    const std::uint32_t offset = 54;
    const std::uint32_t info_size = 40;
    const std::uint32_t width = 4;
    const std::uint32_t height = 2;
    const std::uint16_t planes = 1;
    const std::uint16_t bits = 24;
    std::memcpy(bytes.data() + 2, &file_size, 4);
    std::memcpy(bytes.data() + 10, &offset, 4);
    std::memcpy(bytes.data() + 14, &info_size, 4);
    std::memcpy(bytes.data() + 18, &width, 4);
    std::memcpy(bytes.data() + 22, &height, 4);
    std::memcpy(bytes.data() + 26, &planes, 2);
    std::memcpy(bytes.data() + 28, &bits, 2);
    std::memcpy(bytes.data() + 34, &pixel_bytes, 4);
    for (std::size_t index = 54; index < bytes.size(); ++index) bytes[index] = 0x80;
    return bytes;
}

} // namespace

int wmain() {
    wchar_t temporary[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, temporary)) return 2;
    const std::wstring source = std::wstring(temporary) + L"geodark-imaging-test.bmp";
    const std::wstring invalid = std::wstring(temporary) + L"geodark-imaging-invalid.png";
    {
        std::ofstream output(source, std::ios::binary);
        const auto bytes = tiny_bmp();
        output.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    {
        std::ofstream output(invalid, std::ios::binary);
        output << "not an image";
    }
    std::wstring extension;
    std::wstring error;
    if (!geodark::validate_background_image(source, &extension, error) || extension != L".bmp") {
        std::cerr << "valid BMP was rejected\n";
        DeleteFileW(source.c_str());
        DeleteFileW(invalid.c_str());
        return 1;
    }
    if (geodark::validate_background_image(invalid, nullptr, error)) {
        std::cerr << "invalid image was accepted\n";
        DeleteFileW(source.c_str());
        DeleteFileW(invalid.c_str());
        return 1;
    }
    std::wstring managed;
    const bool imported = geodark::import_background_image(source, managed, error);
    if (!imported || managed == source) {
        std::cerr << "import failed imported=" << imported
                  << " managed_length=" << managed.size()
                  << " error_length=" << error.size() << '\n';
        WideCharToMultiByte(CP_UTF8, 0, error.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<std::size_t>(WideCharToMultiByte(
            CP_UTF8, 0, error.c_str(), -1, nullptr, 0, nullptr, nullptr)), '\0');
        WideCharToMultiByte(CP_UTF8, 0, error.c_str(), -1, utf8.data(),
                            static_cast<int>(utf8.size()), nullptr, nullptr);
        std::cerr << utf8 << '\n';
        DeleteFileW(source.c_str());
        DeleteFileW(invalid.c_str());
        return 1;
    }
    DeleteFileW(source.c_str());
    if (!geodark::validate_background_image(managed, nullptr, error)) {
        std::cerr << "managed copy did not survive deleting its source\n";
        DeleteFileW(managed.c_str());
        DeleteFileW(invalid.c_str());
        return 1;
    }
    DeleteFileW(managed.c_str());
    DeleteFileW(invalid.c_str());
    std::cout << "background image import tests passed\n";
    return 0;
}
