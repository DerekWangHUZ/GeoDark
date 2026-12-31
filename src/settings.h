#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace geodark {

inline constexpr wchar_t config_key[] = L"Software\\GeoDark\\Config";
inline constexpr wchar_t state_key[] = L"Software\\GeoDark\\State";
// UI -> core one-shot intent command. The UI never writes State directly;
// it records a sequence-stamped command here and signals manual_event_name.
inline constexpr wchar_t override_command_key[] = L"Software\\GeoDark\\OverrideCommand";
inline constexpr wchar_t theme_key[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
inline constexpr wchar_t refresh_event_name[] = L"Local\\GeoDarkRefreshLocation";
inline constexpr wchar_t manual_event_name[] = L"Local\\GeoDarkManualOverride";
inline constexpr wchar_t core_mutex_name[] = L"Local\\GeoDarkCore";

enum class LocationMode : DWORD { Windows = 0, Manual = 1 };
enum class LocationSource : DWORD { None = 0, Windows = 1, Cached = 2, Manual = 3 };

struct Config {
    std::int64_t revision = 0;
    bool auto_theme_enabled = true;
    bool wallpaper_enabled = false;
    bool lockscreen_sync = false;
    std::uint64_t wallpaper_generation = 0;
    std::uint64_t lockscreen_generation = 0;
    std::wstring wallpaper_day_path;
    std::wstring wallpaper_night_path;
    LocationMode location_mode = LocationMode::Windows;
    double manual_latitude = 0.0;
    double manual_longitude = 0.0;
    bool has_manual_coordinates = false;
    int sunrise_offset_minutes = 0;
    int sunset_offset_minutes = 0;
};

struct EffectState {
    std::wstring applied_key;
    std::wstring failure_key;
    std::wstring error;
    int retry_count = 0;
    std::int64_t next_retry_utc = 0;
    std::int64_t last_attempt_utc = 0;
    std::int64_t last_success_utc = 0;
};

struct State {
    bool has_location = false;
    double latitude = 0.0;
    double longitude = 0.0;
    double accuracy_meters = 0.0;
    std::int64_t location_utc = 0;
    std::int64_t last_attempt_utc = 0;
    LocationSource active_source = LocationSource::None;
    std::wstring location_error;
    std::wstring theme_error;
    bool expected_light = false;
    std::int64_t next_switch_utc = 0;
    std::int64_t next_sunrise_utc = 0;
    std::int64_t next_sunset_utc = 0;
    bool polar = false;
    bool override_active = false;
    bool override_phase_light = false;
    std::int64_t override_until_utc = 0;
    EffectState wallpaper;
    EffectState lockscreen;
};

struct ThemeValues {
    int apps = -1;
    int system = -1;
};

// UI -> core command payload consumed by the core in override_command_key.
struct OverrideCommand {
    std::int64_t sequence = 0;   // monotonically increasing command id
    bool lock = false;           // lock the current solar phase as manual intent
    std::int64_t until_utc = 0;  // phase boundary provided by the UI
};

Config load_config();
bool save_config(Config& config);
enum class ConfigMutation { Apply, Retry, Reject };
enum class ConfigUpdateResult { Ok, Conflict, Invalid, IoError };
using ConfigMutator = std::function<ConfigMutation(Config&)>;
ConfigUpdateResult update_config_snapshot(const ConfigMutator& mutate, Config& saved);
State load_state();
bool save_state(const State& state);
bool state_initialized();
std::vector<std::uint8_t> encode_config(const Config& config);
bool decode_config(const std::uint8_t* data, std::size_t size, Config& config);
std::vector<std::uint8_t> encode_state(const State& state);
bool decode_state(const std::uint8_t* data, std::size_t size, State& state);
bool has_automation(const Config& config);
OverrideCommand load_override_command();
bool save_override_command(const OverrideCommand& command);
std::int64_t next_override_sequence();
ThemeValues read_theme();
bool apply_theme(bool light);
std::int64_t utc_now();
std::wstring format_local_time(std::int64_t utc_seconds);
std::wstring format_local_clock_hms();
const wchar_t* location_source_name(LocationSource source);
bool parse_coordinate(const std::wstring& text, double min_val, double max_val, double& result);
bool parse_offset_minutes(const std::wstring& text, int& result);
std::wstring module_directory();
std::wstring core_executable_path();
bool startup_enabled();
bool set_startup_enabled(bool enabled);
bool core_running();
bool launch_core();
bool signal_location_refresh();
bool signal_manual_override();

} // namespace geodark
