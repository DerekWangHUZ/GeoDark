#include "settings.h"

#include <algorithm>
#include <cstring>
#include <cmath>
#include <cwchar>
#include <cwctype>
#include <limits>
#include <string>
#include <vector>

namespace geodark {
namespace {

constexpr std::int64_t unix_to_filetime_seconds = 11644473600LL;
constexpr std::uint32_t config_magic = 0x32434447; // GDC2
constexpr std::uint32_t state_magic = 0x32534447;  // GDS2
constexpr std::uint32_t snapshot_version = 2;
constexpr std::size_t maximum_snapshot_size = 64 * 1024;

class Writer {
public:
    void u8(bool value) { bytes_.push_back(value ? 1 : 0); }
    void u32(std::uint32_t value) {
        for (int shift = 0; shift < 32; shift += 8) bytes_.push_back(static_cast<std::uint8_t>(value >> shift));
    }
    void u64(std::uint64_t value) {
        for (int shift = 0; shift < 64; shift += 8) bytes_.push_back(static_cast<std::uint8_t>(value >> shift));
    }
    void i64(std::int64_t value) { u64(static_cast<std::uint64_t>(value)); }
    void f64(double value) {
        std::uint64_t bits = 0;
        static_assert(sizeof(bits) == sizeof(value));
        std::memcpy(&bits, &value, sizeof(bits));
        u64(bits);
    }
    void text(const std::wstring& value) {
        const auto count = static_cast<std::uint32_t>(std::min<std::size_t>(
            value.size(), static_cast<std::size_t>(maximum_snapshot_size / 2)));
        u32(count);
        const auto* begin = reinterpret_cast<const std::uint8_t*>(value.data());
        bytes_.insert(bytes_.end(), begin, begin + count * sizeof(wchar_t));
    }
    const std::vector<std::uint8_t>& bytes() const { return bytes_; }

private:
    std::vector<std::uint8_t> bytes_;
};

class Reader {
public:
    Reader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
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
    bool i64(std::int64_t& value) {
        std::uint64_t bits = 0;
        if (!u64(bits)) return false;
        value = static_cast<std::int64_t>(bits);
        return true;
    }
    bool f64(double& value) {
        std::uint64_t bits = 0;
        if (!u64(bits)) return false;
        std::memcpy(&value, &bits, sizeof(value));
        return std::isfinite(value);
    }
    bool text(std::wstring& value) {
        std::uint32_t count = 0;
        if (!u32(count) || count > maximum_snapshot_size / 2 ||
            !take(static_cast<std::size_t>(count) * sizeof(wchar_t))) return false;
        if (count == 0) {
            value.clear();
            return true;
        }
        value.assign(reinterpret_cast<const wchar_t*>(data_ + at_), count);
        at_ += static_cast<std::size_t>(count) * sizeof(wchar_t);
        if (value.find(L'\0') != std::wstring::npos) return false;
        return true;
    }
    bool done() const { return at_ == size_; }

private:
    bool take(std::size_t count) const {
        return count <= size_ && at_ <= size_ - count;
    }
    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t at_ = 0;
};

HKEY open_key(const wchar_t* path, REGSAM access, bool create) {
    HKEY key = nullptr;
    const LONG status = create
        ? RegCreateKeyExW(HKEY_CURRENT_USER, path, 0, nullptr, 0, access, nullptr, &key, nullptr)
        : RegOpenKeyExW(HKEY_CURRENT_USER, path, 0, access, &key);
    return status == ERROR_SUCCESS ? key : nullptr;
}

DWORD read_dword(HKEY key, const wchar_t* name, DWORD fallback) {
    DWORD type = 0;
    DWORD size = sizeof(DWORD);
    DWORD value = 0;
    return key && RegQueryValueExW(key, name, nullptr, &type,
                                  reinterpret_cast<BYTE*>(&value), &size) == ERROR_SUCCESS &&
                   type == REG_DWORD && size == sizeof(DWORD)
        ? value : fallback;
}

std::wstring read_string(HKEY key, const wchar_t* name) {
    if (!key) return {};
    DWORD type = 0;
    DWORD size = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
        type != REG_SZ || size < sizeof(wchar_t) || size > 4096) return {};
    std::wstring value(size / sizeof(wchar_t), L'\0');
    if (RegQueryValueExW(key, name, nullptr, &type,
                         reinterpret_cast<BYTE*>(value.data()), &size) != ERROR_SUCCESS) return {};
    value.resize(wcsnlen_s(value.c_str(), value.size()));
    return value;
}

double parse_double_fallback(const std::wstring& value, double fallback) {
    if (value.empty()) return fallback;
    wchar_t* end = nullptr;
    const double parsed = wcstod(value.c_str(), &end);
    return end != value.c_str() && *end == L'\0' && std::isfinite(parsed) ? parsed : fallback;
}

std::int64_t parse_i64(const std::wstring& value, std::int64_t fallback = 0) {
    if (value.empty()) return fallback;
    wchar_t* end = nullptr;
    const auto parsed = _wcstoi64(value.c_str(), &end, 10);
    return end != value.c_str() && *end == L'\0' ? parsed : fallback;
}

bool write_dword(HKEY key, const wchar_t* name, DWORD value) {
    return key && RegSetValueExW(key, name, 0, REG_DWORD,
                                reinterpret_cast<const BYTE*>(&value), sizeof(value)) == ERROR_SUCCESS;
}

bool write_string(HKEY key, const wchar_t* name, const std::wstring& value) {
    return key && RegSetValueExW(key, name, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(value.c_str()),
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

std::vector<std::uint8_t> read_binary(HKEY key, const wchar_t* name) {
    std::vector<std::uint8_t> value;
    if (!key) return value;
    DWORD type = 0;
    DWORD size = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
        type != REG_BINARY || size == 0 || size > maximum_snapshot_size) return value;
    value.resize(size);
    if (RegQueryValueExW(key, name, nullptr, &type, value.data(), &size) != ERROR_SUCCESS)
        value.clear();
    else value.resize(size);
    return value;
}

bool write_binary(HKEY key, const wchar_t* name, const std::vector<std::uint8_t>& value) {
    return key && !value.empty() &&
        RegSetValueExW(key, name, 0, REG_BINARY, value.data(),
                       static_cast<DWORD>(value.size())) == ERROR_SUCCESS;
}

void encode_effect(Writer& writer, const EffectState& effect) {
    writer.text(effect.applied_key);
    writer.text(effect.failure_key);
    writer.text(effect.error);
    writer.u32(static_cast<std::uint32_t>(std::clamp(effect.retry_count, 0, 3)));
    writer.i64(effect.next_retry_utc);
    writer.i64(effect.last_attempt_utc);
    writer.i64(effect.last_success_utc);
}

bool decode_effect(Reader& reader, EffectState& effect) {
    std::uint32_t retries = 0;
    if (!reader.text(effect.applied_key) || !reader.text(effect.failure_key) ||
        !reader.text(effect.error) || !reader.u32(retries) ||
        !reader.i64(effect.next_retry_utc) || !reader.i64(effect.last_attempt_utc) ||
        !reader.i64(effect.last_success_utc)) return false;
    effect.retry_count = static_cast<int>(std::min<std::uint32_t>(retries, 3));
    return true;
}

void normalize_config(Config& result) {
    result.revision = std::max<std::int64_t>(result.revision, 0);
    result.sunrise_offset_minutes = std::clamp(result.sunrise_offset_minutes, -120, 120);
    result.sunset_offset_minutes = std::clamp(result.sunset_offset_minutes, -120, 120);
    if (!result.wallpaper_enabled) result.lockscreen_sync = false;
    if (result.manual_latitude < -90.0 || result.manual_latitude > 90.0 ||
        result.manual_longitude < -180.0 || result.manual_longitude > 180.0 ||
        !std::isfinite(result.manual_latitude) || !std::isfinite(result.manual_longitude))
        result.has_manual_coordinates = false;
}

bool config_values_valid(const Config& config) {
    return config.sunrise_offset_minutes >= -120 && config.sunrise_offset_minutes <= 120 &&
        config.sunset_offset_minutes >= -120 && config.sunset_offset_minutes <= 120 &&
        std::isfinite(config.manual_latitude) && std::isfinite(config.manual_longitude) &&
        config.manual_latitude >= -90 && config.manual_latitude <= 90 &&
        config.manual_longitude >= -180 && config.manual_longitude <= 180;
}

std::wstring decimal(double value) {
    wchar_t buffer[64];
    swprintf_s(buffer, L"%.8f", value);
    return buffer;
}

std::wstring number(std::int64_t value) { return std::to_wstring(value); }

std::wstring trim_ws(const std::wstring& input) {
    std::size_t first = 0;
    while (first < input.size() && std::iswspace(input[first])) ++first;
    std::size_t last = input.size();
    while (last > first && std::iswspace(input[last - 1])) --last;
    return input.substr(first, last - first);
}

} // namespace

std::vector<std::uint8_t> encode_config(const Config& config) {
    Writer writer;
    writer.u32(config_magic);
    writer.u32(snapshot_version);
    writer.i64(config.revision);
    writer.u8(config.auto_theme_enabled);
    writer.u8(config.wallpaper_enabled);
    writer.u8(config.lockscreen_sync);
    writer.u8(config.has_manual_coordinates);
    writer.u64(config.wallpaper_generation);
    writer.u64(config.lockscreen_generation);
    writer.text(config.wallpaper_day_path);
    writer.text(config.wallpaper_night_path);
    writer.u32(static_cast<std::uint32_t>(config.location_mode));
    writer.f64(config.manual_latitude);
    writer.f64(config.manual_longitude);
    writer.u32(static_cast<std::uint32_t>(config.sunrise_offset_minutes));
    writer.u32(static_cast<std::uint32_t>(config.sunset_offset_minutes));
    return writer.bytes();
}

bool decode_config(const std::uint8_t* data, std::size_t size, Config& config) {
    if (!data || size < 8 || size > maximum_snapshot_size) return false;
    Reader reader(data, size);
    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    std::uint32_t location = 0;
    std::uint32_t sunrise = 0;
    std::uint32_t sunset = 0;
    Config result;
    if (!reader.u32(magic) || magic != config_magic || !reader.u32(version) ||
        version != snapshot_version || !reader.i64(result.revision) ||
        !reader.u8(result.auto_theme_enabled) || !reader.u8(result.wallpaper_enabled) ||
        !reader.u8(result.lockscreen_sync) || !reader.u8(result.has_manual_coordinates) ||
        !reader.u64(result.wallpaper_generation) || !reader.u64(result.lockscreen_generation) ||
        !reader.text(result.wallpaper_day_path) || !reader.text(result.wallpaper_night_path) ||
        !reader.u32(location) || location > 1 ||
        !reader.f64(result.manual_latitude) || !reader.f64(result.manual_longitude) ||
        !reader.u32(sunrise) || !reader.u32(sunset) || !reader.done()) return false;
    result.location_mode = static_cast<LocationMode>(location);
    const auto sunrise_signed = static_cast<std::int32_t>(sunrise);
    const auto sunset_signed = static_cast<std::int32_t>(sunset);
    if (sunrise_signed < -120 || sunrise_signed > 120 ||
        sunset_signed < -120 || sunset_signed > 120) return false;
    result.sunrise_offset_minutes = sunrise_signed;
    result.sunset_offset_minutes = sunset_signed;
    normalize_config(result);
    config = std::move(result);
    return true;
}

std::vector<std::uint8_t> encode_state(const State& state) {
    Writer writer;
    writer.u32(state_magic);
    writer.u32(snapshot_version);
    writer.u8(state.has_location);
    writer.f64(state.latitude);
    writer.f64(state.longitude);
    writer.f64(state.accuracy_meters);
    writer.i64(state.location_utc);
    writer.i64(state.last_attempt_utc);
    writer.u32(static_cast<std::uint32_t>(state.active_source));
    writer.text(state.location_error);
    writer.text(state.theme_error);
    writer.u8(state.expected_light);
    writer.i64(state.next_switch_utc);
    writer.i64(state.next_sunrise_utc);
    writer.i64(state.next_sunset_utc);
    writer.u8(state.polar);
    writer.u8(state.override_active);
    writer.u8(state.override_phase_light);
    writer.i64(state.override_until_utc);
    encode_effect(writer, state.wallpaper);
    encode_effect(writer, state.lockscreen);
    return writer.bytes();
}

bool decode_state(const std::uint8_t* data, std::size_t size, State& state) {
    if (!data || size < 8 || size > maximum_snapshot_size) return false;
    Reader reader(data, size);
    std::uint32_t magic = 0;
    std::uint32_t version = 0;
    std::uint32_t source = 0;
    State result;
    if (!reader.u32(magic) || magic != state_magic || !reader.u32(version) ||
        version != snapshot_version || !reader.u8(result.has_location) ||
        !reader.f64(result.latitude) || !reader.f64(result.longitude) ||
        !reader.f64(result.accuracy_meters) || !reader.i64(result.location_utc) ||
        !reader.i64(result.last_attempt_utc) || !reader.u32(source) || source > 3 ||
        !reader.text(result.location_error) || !reader.text(result.theme_error) ||
        !reader.u8(result.expected_light) || !reader.i64(result.next_switch_utc) ||
        !reader.i64(result.next_sunrise_utc) || !reader.i64(result.next_sunset_utc) ||
        !reader.u8(result.polar) || !reader.u8(result.override_active) ||
        !reader.u8(result.override_phase_light) || !reader.i64(result.override_until_utc) ||
        !decode_effect(reader, result.wallpaper) || !decode_effect(reader, result.lockscreen) ||
        !reader.done()) return false;
    result.active_source = static_cast<LocationSource>(source);
    if (result.latitude < -90.0 || result.latitude > 90.0 ||
        result.longitude < -180.0 || result.longitude > 180.0)
        result.has_location = false;
    state = std::move(result);
    return true;
}

bool has_automation(const Config& config) {
    return config.auto_theme_enabled || config.wallpaper_enabled;
}

Config load_config() {
    Config result;
    HKEY key = open_key(config_key, KEY_READ, false);
    if (!key) return result;
    Config decoded;
    auto snapshot = read_binary(key, L"SnapshotV2");
    if (!snapshot.empty() && decode_config(snapshot.data(), snapshot.size(), decoded)) {
        RegCloseKey(key);
        return decoded;
    }
    HANDLE migration_guard = CreateMutexW(nullptr, FALSE, L"Local\\GeoDarkConfigPublish");
    const DWORD guard_state = migration_guard ? WaitForSingleObject(migration_guard, 5000)
                                              : WAIT_FAILED;
    const bool guarded = guard_state == WAIT_OBJECT_0 || guard_state == WAIT_ABANDONED;
    if (guarded) {
        snapshot = read_binary(key, L"SnapshotV2");
        if (!snapshot.empty() && decode_config(snapshot.data(), snapshot.size(), decoded)) {
            RegCloseKey(key);
            ReleaseMutex(migration_guard);
            CloseHandle(migration_guard);
            return decoded;
        }
    }
    // Version 1 stored each field as a separate registry value. Preserve all of
    // them and atomically publish one coherent v2 snapshot before any new UI can save.
    result.auto_theme_enabled = read_dword(key, L"AutoEnabled", 1) != 0;
    result.location_mode = read_dword(key, L"LocationMode", 0) == 1
        ? LocationMode::Manual : LocationMode::Windows;
    result.has_manual_coordinates = read_dword(key, L"HasManualCoordinates", 0) != 0;
    result.manual_latitude = parse_double_fallback(read_string(key, L"ManualLatitude"), 0.0);
    result.manual_longitude = parse_double_fallback(read_string(key, L"ManualLongitude"), 0.0);
    result.sunrise_offset_minutes = std::clamp(
        static_cast<int>(read_dword(key, L"SunriseOffsetMinutes", 0)), -120, 120);
    result.sunset_offset_minutes = std::clamp(
        static_cast<int>(read_dword(key, L"SunsetOffsetMinutes", 0)), -120, 120);
    RegCloseKey(key);
    result.revision = 1;
    normalize_config(result);
    if (guarded) {
        HKEY write_key = open_key(config_key, KEY_SET_VALUE, true);
        write_binary(write_key, L"SnapshotV2", encode_config(result));
        if (write_key) RegCloseKey(write_key);
        ReleaseMutex(migration_guard);
    }
    if (migration_guard) CloseHandle(migration_guard);
    return result;
}

bool save_config(Config& config) {
    normalize_config(config);
    if (!config_values_valid(config)) return false;
    const Config desired = config;
    Config saved;
    const auto result = update_config_snapshot([&](Config& fresh) {
        if (fresh.revision != desired.revision) return ConfigMutation::Retry;
        fresh = desired;
        return ConfigMutation::Apply;
    }, saved);
    if (result != ConfigUpdateResult::Ok) return false;
    config = std::move(saved);
    return true;
}

ConfigUpdateResult update_config_snapshot(const ConfigMutator& mutate, Config& saved) {
    // Serialize read, domain mutation and single-value publish across open
    // control centers. The named mutex is session-local and carries no data.
    HANDLE publish_guard = CreateMutexW(nullptr, FALSE, L"Local\\GeoDarkConfigPublish");
    if (!publish_guard) return ConfigUpdateResult::IoError;
    const DWORD guard_state = WaitForSingleObject(publish_guard, 5000);
    if (guard_state != WAIT_OBJECT_0 && guard_state != WAIT_ABANDONED) {
        CloseHandle(publish_guard);
        return ConfigUpdateResult::Conflict;
    }
    const Config current = load_config();
    if (current.revision == std::numeric_limits<std::int64_t>::max()) {
        ReleaseMutex(publish_guard);
        CloseHandle(publish_guard);
        return ConfigUpdateResult::IoError;
    }
    Config next = current;
    const ConfigMutation mutation = mutate(next);
    if (mutation == ConfigMutation::Retry) {
        ReleaseMutex(publish_guard);
        CloseHandle(publish_guard);
        return ConfigUpdateResult::Conflict;
    }
    if (mutation == ConfigMutation::Reject) {
        ReleaseMutex(publish_guard);
        CloseHandle(publish_guard);
        return ConfigUpdateResult::Invalid;
    }
    normalize_config(next);
    if (!config_values_valid(next)) {
        ReleaseMutex(publish_guard);
        CloseHandle(publish_guard);
        return ConfigUpdateResult::Invalid;
    }
    next.revision = current.revision + 1;
    HKEY key = open_key(config_key, KEY_SET_VALUE, true);
    if (!key) {
        ReleaseMutex(publish_guard);
        CloseHandle(publish_guard);
        return ConfigUpdateResult::IoError;
    }
    const bool success = write_binary(key, L"SnapshotV2", encode_config(next));
    RegCloseKey(key);
    ReleaseMutex(publish_guard);
    CloseHandle(publish_guard);
    if (!success) return ConfigUpdateResult::IoError;
    saved = std::move(next);
    return ConfigUpdateResult::Ok;
}

State load_state() {
    State result;
    HKEY key = open_key(state_key, KEY_READ, false);
    if (!key) return result;
    const auto snapshot = read_binary(key, L"SnapshotV2");
    State decoded;
    if (!snapshot.empty() && decode_state(snapshot.data(), snapshot.size(), decoded)) {
        RegCloseKey(key);
        return decoded;
    }
    result.has_location = read_dword(key, L"HasLocation", 0) != 0;
    result.latitude = parse_double_fallback(read_string(key, L"Latitude"), 0.0);
    result.longitude = parse_double_fallback(read_string(key, L"Longitude"), 0.0);
    result.accuracy_meters = parse_double_fallback(read_string(key, L"AccuracyMeters"), 0.0);
    result.location_utc = parse_i64(read_string(key, L"LocationUtc"));
    result.last_attempt_utc = parse_i64(read_string(key, L"LastAttemptUtc"));
    result.active_source = static_cast<LocationSource>(read_dword(key, L"ActiveSource", 0));
    result.location_error = read_string(key, L"LocationError");
    result.theme_error = read_string(key, L"ThemeError");
    result.expected_light = read_dword(key, L"ExpectedLight", 0) != 0;
    result.next_switch_utc = parse_i64(read_string(key, L"NextSwitchUtc"));
    result.next_sunrise_utc = parse_i64(read_string(key, L"NextSunriseUtc"));
    result.next_sunset_utc = parse_i64(read_string(key, L"NextSunsetUtc"));
    result.polar = read_dword(key, L"Polar", 0) != 0;
    result.override_active = read_dword(key, L"OverrideActive", 0) != 0;
    result.override_phase_light = read_dword(key, L"OverridePhaseLight", 0) != 0;
    result.override_until_utc = parse_i64(read_string(key, L"OverrideUntilUtc"));
    RegCloseKey(key);
    if (!std::isfinite(result.latitude) || !std::isfinite(result.longitude) ||
        result.latitude < -90.0 || result.latitude > 90.0 ||
        result.longitude < -180.0 || result.longitude > 180.0) result.has_location = false;
    return result;
}

bool save_state(const State& state) {
    HKEY key = open_key(state_key, KEY_SET_VALUE, true);
    if (!key) return false;
    const bool success = write_binary(key, L"SnapshotV2", encode_state(state));
    RegCloseKey(key);
    return success;
}

bool state_initialized() {
    HKEY key = open_key(state_key, KEY_READ, false);
    if (!key) return false;
    const bool initialized = !read_binary(key, L"SnapshotV2").empty() ||
        RegQueryValueExW(key, L"HasLocation", nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(key);
    return initialized;
}

OverrideCommand load_override_command() {
    OverrideCommand result;
    HKEY key = open_key(override_command_key, KEY_READ, false);
    if (!key) return result;
    result.sequence = parse_i64(read_string(key, L"Sequence"));
    result.lock = read_dword(key, L"Lock", 0) != 0;
    result.until_utc = parse_i64(read_string(key, L"UntilUtc"));
    RegCloseKey(key);
    if (result.sequence < 0) result.sequence = 0;
    if (result.until_utc < 0) result.until_utc = 0;
    return result;
}

bool save_override_command(const OverrideCommand& command) {
    if (command.sequence < 0 || command.until_utc < 0) return false;
    HKEY key = open_key(override_command_key, KEY_SET_VALUE, true);
    if (!key) return false;
    const bool success =
        write_string(key, L"Sequence", number(command.sequence)) &&
        write_dword(key, L"Lock", command.lock ? 1 : 0) &&
        write_string(key, L"UntilUtc", number(command.until_utc));
    RegCloseKey(key);
    return success;
}

std::int64_t next_override_sequence() {
    const std::int64_t current = load_override_command().sequence;
    return current < 0 ? 1 : current + 1;
}

ThemeValues read_theme() {
    ThemeValues result;
    HKEY key = open_key(theme_key, KEY_READ, false);
    if (!key) return result;
    result.apps = static_cast<int>(read_dword(key, L"AppsUseLightTheme", 0xFFFFFFFF));
    result.system = static_cast<int>(read_dword(key, L"SystemUsesLightTheme", 0xFFFFFFFF));
    RegCloseKey(key);
    return result;
}

bool apply_theme(bool light) {
    const ThemeValues current = read_theme();
    const int value = light ? 1 : 0;
    if (current.apps == value && current.system == value) return true;
    HKEY key = open_key(theme_key, KEY_SET_VALUE, true);
    if (!key) return false;
    bool success = true;
    if (current.apps != value) success = write_dword(key, L"AppsUseLightTheme", value) && success;
    if (current.system != value) success = write_dword(key, L"SystemUsesLightTheme", value) && success;
    RegCloseKey(key);
    if (!success) return false;
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"ImmersiveColorSet"),
                        SMTO_ABORTIFHUNG | SMTO_BLOCK, 1500, &ignored);
    return true;
}

std::int64_t utc_now() {
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER value{};
    value.LowPart = ft.dwLowDateTime;
    value.HighPart = ft.dwHighDateTime;
    return static_cast<std::int64_t>(value.QuadPart / 10000000ULL) - unix_to_filetime_seconds;
}

std::wstring format_local_time(std::int64_t utc_seconds) {
    if (utc_seconds <= 0) return L"—";
    const ULONGLONG ticks = static_cast<ULONGLONG>(utc_seconds + unix_to_filetime_seconds) * 10000000ULL;
    FILETIME ft{static_cast<DWORD>(ticks), static_cast<DWORD>(ticks >> 32)};
    SYSTEMTIME utc{}, local{};
    if (!FileTimeToSystemTime(&ft, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
        return L"—";
    wchar_t text[48];
    swprintf_s(text, L"%04u-%02u-%02u %02u:%02u", local.wYear, local.wMonth,
               local.wDay, local.wHour, local.wMinute);
    return text;
}

std::wstring format_local_clock_hms() {
    SYSTEMTIME local{};
    GetLocalTime(&local);
    wchar_t text[16];
    swprintf_s(text, L"%02u:%02u:%02u", local.wHour, local.wMinute, local.wSecond);
    return text;
}

const wchar_t* location_source_name(LocationSource source) {
    switch (source) {
    case LocationSource::Windows: return L"Windows 定位";
    case LocationSource::Cached: return L"上次有效位置";
    case LocationSource::Manual: return L"手动坐标";
    default: return L"未取得";
    }
}

bool parse_coordinate(const std::wstring& text, double min_val, double max_val, double& result) {
    const std::wstring trimmed = trim_ws(text);
    if (trimmed.empty()) return false;
    wchar_t* end = nullptr;
    const double parsed = wcstod(trimmed.c_str(), &end);
    if (end == trimmed.c_str() || *end != L'\0' || !std::isfinite(parsed)) return false;
    if (parsed < min_val || parsed > max_val) return false;
    result = parsed;
    return true;
}

bool parse_offset_minutes(const std::wstring& text, int& result) {
    const std::wstring trimmed = trim_ws(text);
    if (trimmed.empty()) return false;
    wchar_t* end = nullptr;
    const long parsed = wcstol(trimmed.c_str(), &end, 10);
    if (end == trimmed.c_str() || *end != L'\0' || parsed < -120 || parsed > 120) return false;
    result = static_cast<int>(parsed);
    return true;
}

std::wstring module_directory() {
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    std::wstring result(path, length);
    const auto slash = result.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : result.substr(0, slash);
}

std::wstring core_executable_path() { return module_directory() + L"\\GeoDark.exe"; }

bool startup_enabled() {
    HKEY key = open_key(L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_READ, false);
    if (!key) return false;
    const bool enabled = !read_string(key, L"GeoDark").empty();
    RegCloseKey(key);
    return enabled;
}

bool set_startup_enabled(bool enabled) {
    HKEY key = open_key(L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", KEY_SET_VALUE, enabled);
    if (!key) return !enabled;
    const std::wstring command = L"\"" + core_executable_path() + L"\"";
    const LONG deletion = enabled ? ERROR_SUCCESS : RegDeleteValueW(key, L"GeoDark");
    const bool success = enabled ? write_string(key, L"GeoDark", command)
                                 : deletion == ERROR_SUCCESS || deletion == ERROR_FILE_NOT_FOUND;
    RegCloseKey(key);
    return success;
}

bool core_running() {
    HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, core_mutex_name);
    if (!mutex) return false;
    CloseHandle(mutex);
    return true;
}

bool launch_core() {
    if (core_running()) return true;
    std::wstring command = L"\"" + core_executable_path() + L"\"";
    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION process{};
    const BOOL success = CreateProcessW(core_executable_path().c_str(), command.data(),
                                        nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                                        &startup, &process);
    if (success) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    return success != FALSE;
}

bool signal_location_refresh() {
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, refresh_event_name);
    if (!event) return false;
    const BOOL signaled = SetEvent(event);
    CloseHandle(event);
    return signaled != FALSE;
}

bool signal_manual_override() {
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, manual_event_name);
    if (!event) return false;
    const BOOL signaled = SetEvent(event);
    CloseHandle(event);
    return signaled != FALSE;
}

} // namespace geodark
