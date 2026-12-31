#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace geodark {

inline constexpr std::uint32_t apply_protocol_magic = 0x324A4447; // GDJ2
inline constexpr std::uint32_t apply_protocol_version = 2;

enum class ApplyCode : std::uint32_t {
    Ok = 0,
    NotRequested = 1,
    MissingFile = 2,
    InvalidImage = 3,
    AccessDenied = 4,
    SystemFailure = 5,
};

struct ApplyTarget {
    bool wanted = false;
    std::wstring key;
    std::wstring path;
};

struct ApplyJob {
    std::uint64_t id = 0;
    bool light = false;
    ApplyTarget wallpaper;
    ApplyTarget lockscreen;
};

struct ApplyResult {
    ApplyCode wallpaper = ApplyCode::NotRequested;
    ApplyCode lockscreen = ApplyCode::NotRequested;
};

bool encode_apply_job(const ApplyJob& job, std::vector<std::uint8_t>& bytes);
bool decode_apply_job(const std::uint8_t* data, std::size_t size, ApplyJob& job);
bool encode_apply_result(const std::uint64_t job_id, const ApplyResult& result,
                         std::vector<std::uint8_t>& bytes);
bool decode_apply_result(const std::uint8_t* data, std::size_t size,
                         std::uint64_t& job_id, ApplyResult& result);
bool apply_result_transient(ApplyCode code);

} // namespace geodark
