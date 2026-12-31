#include "apply_protocol.h"

#include <windows.h>

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool send_job(const std::wstring& worker, geodark::ApplyJob& job,
              geodark::ApplyResult& result) {
    SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
    HANDLE job_read = nullptr, job_write = nullptr;
    HANDLE result_read = nullptr, result_write = nullptr;
    if (!CreatePipe(&job_read, &job_write, &security, 64 * 1024) ||
        !CreatePipe(&result_read, &result_write, &security, 4096)) return false;
    SetHandleInformation(job_write, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(result_read, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW startup{sizeof(startup)};
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = job_read;
    startup.hStdOutput = result_write;
    startup.hStdError = result_write;
    PROCESS_INFORMATION process{};
    wchar_t handle_arguments[80];
    swprintf_s(handle_arguments, L" %llx %llx",
               static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(job_read)),
               static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(result_write)));
    std::wstring command = L"\"" + worker + L"\"" + handle_arguments;
    const BOOL created = CreateProcessW(worker.c_str(), command.data(), nullptr, nullptr,
                                        TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                                        &startup, &process);
    CloseHandle(job_read);
    CloseHandle(result_write);
    if (!created) {
        CloseHandle(job_write);
        CloseHandle(result_read);
        return false;
    }
    std::vector<std::uint8_t> request;
    bool ok = geodark::encode_apply_job(job, request);
    DWORD written = 0;
    ok = ok && WriteFile(job_write, request.data(), static_cast<DWORD>(request.size()),
                         &written, nullptr) && written == request.size();
    CloseHandle(job_write);
    const DWORD wait = WaitForSingleObject(process.hProcess, 15000);
    DWORD exit_code = 0;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    std::vector<std::uint8_t> response;
    std::uint8_t buffer[256];
    for (;;) {
        DWORD read = 0;
        if (!ReadFile(result_read, buffer, sizeof(buffer), &read, nullptr) || read == 0) break;
        response.insert(response.end(), buffer, buffer + read);
    }
    CloseHandle(result_read);
    std::uint64_t id = 0;
    const bool decoded = geodark::decode_apply_result(response.data(), response.size(), id, result) &&
        id == job.id;
    if (!ok || !decoded) {
        std::cerr << "transport write=" << ok << " wait=" << wait << " exit=" << exit_code
                  << " response=" << response.size() << " decoded=" << decoded << '\n';
    }
    return ok && decoded;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 1) return 2;
    std::wstring directory(argv[0]);
    const auto slash = directory.find_last_of(L"\\/");
    directory = slash == std::wstring::npos ? L"" : directory.substr(0, slash + 1);
    geodark::ApplyJob job;
    job.id = 9001;
    job.light = false;
    job.wallpaper = {true, L"w|1|dark|missing.png", L"Z:\\GeoDark\\missing-day.png"};
    job.lockscreen = {true, L"l|1|dark|missing.png", L"Z:\\GeoDark\\missing-night.png"};
    geodark::ApplyResult result;
    if (!send_job(directory + L"GeoDark.Apply.exe", job, result)) {
        std::cerr << "worker did not return a valid result\n";
        return 1;
    }
    if (result.wallpaper != geodark::ApplyCode::MissingFile ||
        result.lockscreen != geodark::ApplyCode::MissingFile) {
        std::cerr << "worker did not report missing files independently\n";
        return 1;
    }
    wchar_t temporary[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, temporary)) return 1;
    const std::wstring invalid_path = std::wstring(temporary) + L"geodark-worker-invalid.png";
    HANDLE invalid_file = CreateFileW(invalid_path.c_str(), GENERIC_WRITE, 0, nullptr,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (invalid_file == INVALID_HANDLE_VALUE) return 1;
    const char invalid_bytes[] = "not an image";
    DWORD written = 0;
    WriteFile(invalid_file, invalid_bytes, sizeof(invalid_bytes) - 1, &written, nullptr);
    CloseHandle(invalid_file);
    job.id = 9002;
    job.wallpaper = {true, L"w|2|dark|missing.png", L"Z:\\GeoDark\\missing-wallpaper.png"};
    job.lockscreen = {true, L"l|2|dark|invalid.png", invalid_path};
    const bool second = send_job(directory + L"GeoDark.Apply.exe", job, result);
    DeleteFileW(invalid_path.c_str());
    if (!second || result.wallpaper != geodark::ApplyCode::MissingFile ||
        result.lockscreen != geodark::ApplyCode::InvalidImage) {
        std::cerr << "worker did not isolate per-effect validation failures\n";
        return 1;
    }
    std::cout << "one-shot worker transport test passed\n";
    return 0;
}
