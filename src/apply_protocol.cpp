#include "apply_protocol.h"

#include <algorithm>
#include <cstddef>

namespace geodark {
namespace {

constexpr std::size_t maximum_message_size = 64 * 1024;

void put_u32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8)
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_u64(std::vector<std::uint8_t>& bytes, std::uint64_t value) {
    for (int shift = 0; shift < 64; shift += 8)
        bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_text(std::vector<std::uint8_t>& bytes, const std::wstring& value) {
    const auto count = static_cast<std::uint32_t>(std::min<std::size_t>(value.size(), 4096));
    put_u32(bytes, count);
    const auto* begin = reinterpret_cast<const std::uint8_t*>(value.data());
    bytes.insert(bytes.end(), begin, begin + count * sizeof(wchar_t));
}

class Input {
public:
    Input(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    bool u8(bool& value) {
        if (!take(1)) return false;
        value = data_[at_++] != 0;
        return true;
    }
    bool u32(std::uint32_t& value) {
        if (!take(4)) return false;
        value = 0;
        for (int shift = 0; shift < 32; shift += 8)
            value |= static_cast<std::uint32_t>(data_[at_++]) << shift;
        return true;
    }
    bool u64(std::uint64_t& value) {
        if (!take(8)) return false;
        value = 0;
        for (int shift = 0; shift < 64; shift += 8)
            value |= static_cast<std::uint64_t>(data_[at_++]) << shift;
        return true;
    }
    bool text(std::wstring& value) {
        std::uint32_t count = 0;
        if (!u32(count) || count > 4096 || !take(static_cast<std::size_t>(count) * sizeof(wchar_t)))
            return false;
        value.assign(reinterpret_cast<const wchar_t*>(data_ + at_), count);
        at_ += static_cast<std::size_t>(count) * sizeof(wchar_t);
        return value.find(L'\0') == std::wstring::npos;
    }
    bool done() const { return at_ == size_; }

private:
    bool take(std::size_t count) const { return count <= size_ && at_ <= size_ - count; }
    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t at_ = 0;
};

void put_target(std::vector<std::uint8_t>& bytes, const ApplyTarget& target) {
    bytes.push_back(target.wanted ? 1 : 0);
    put_text(bytes, target.key);
    put_text(bytes, target.path);
}

bool read_target(Input& input, ApplyTarget& target) {
    return input.u8(target.wanted) && input.text(target.key) && input.text(target.path);
}

} // namespace

bool encode_apply_job(const ApplyJob& job, std::vector<std::uint8_t>& bytes) {
    bytes.clear();
    put_u32(bytes, apply_protocol_magic);
    put_u32(bytes, apply_protocol_version);
    put_u64(bytes, job.id);
    bytes.push_back(job.light ? 1 : 0);
    put_target(bytes, job.wallpaper);
    put_target(bytes, job.lockscreen);
    return bytes.size() <= maximum_message_size;
}

bool decode_apply_job(const std::uint8_t* data, std::size_t size, ApplyJob& job) {
    if (!data || size > maximum_message_size) return false;
    Input input(data, size);
    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    ApplyJob decoded;
    if (!input.u32(magic) || magic != apply_protocol_magic ||
        !input.u32(version) || version != apply_protocol_version ||
        !input.u64(decoded.id) || !input.u8(decoded.light) ||
        !read_target(input, decoded.wallpaper) || !read_target(input, decoded.lockscreen) ||
        !input.done()) return false;
    job = std::move(decoded);
    return true;
}

bool encode_apply_result(const std::uint64_t job_id, const ApplyResult& result,
                         std::vector<std::uint8_t>& bytes) {
    bytes.clear();
    put_u32(bytes, apply_protocol_magic);
    put_u32(bytes, apply_protocol_version);
    put_u64(bytes, job_id);
    put_u32(bytes, static_cast<std::uint32_t>(result.wallpaper));
    put_u32(bytes, static_cast<std::uint32_t>(result.lockscreen));
    return true;
}

bool decode_apply_result(const std::uint8_t* data, std::size_t size,
                         std::uint64_t& job_id, ApplyResult& result) {
    if (!data || size > maximum_message_size) return false;
    Input input(data, size);
    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    std::uint32_t wallpaper = 0;
    std::uint32_t lockscreen = 0;
    std::uint64_t id = 0;
    if (!input.u32(magic) || magic != apply_protocol_magic ||
        !input.u32(version) || version != apply_protocol_version ||
        !input.u64(id) || !input.u32(wallpaper) || !input.u32(lockscreen) ||
        wallpaper > static_cast<std::uint32_t>(ApplyCode::SystemFailure) ||
        lockscreen > static_cast<std::uint32_t>(ApplyCode::SystemFailure) ||
        !input.done()) return false;
    job_id = id;
    result.wallpaper = static_cast<ApplyCode>(wallpaper);
    result.lockscreen = static_cast<ApplyCode>(lockscreen);
    return true;
}

bool apply_result_transient(ApplyCode code) {
    return code == ApplyCode::SystemFailure;
}

} // namespace geodark
