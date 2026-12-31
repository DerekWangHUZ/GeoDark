#include "appearance.h"
#include "apply_protocol.h"
#include "settings.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (condition) return;
    std::cerr << "line " << line << ": " << expression << '\n';
    ++failures;
}

#define CHECK(expression) check((expression), #expression, __LINE__)

using namespace geodark;

void test_snapshot_round_trip() {
    Config config;
    config.revision = 42;
    config.auto_theme_enabled = false;
    config.wallpaper_enabled = true;
    config.lockscreen_sync = true;
    config.wallpaper_generation = 7;
    config.lockscreen_generation = 9;
    config.wallpaper_day_path = L"C:\\images\\day.png";
    config.wallpaper_night_path = L"C:\\images\\night.jpg";
    config.location_mode = LocationMode::Manual;
    config.manual_latitude = 31.230416;
    config.manual_longitude = 121.473701;
    config.has_manual_coordinates = true;
    config.sunrise_offset_minutes = -30;
    config.sunset_offset_minutes = 45;
    const auto bytes = encode_config(config);
    Config decoded;
    CHECK(decode_config(bytes.data(), bytes.size(), decoded));
    CHECK(decoded.revision == 42);
    CHECK(!decoded.auto_theme_enabled);
    CHECK(decoded.wallpaper_enabled && decoded.lockscreen_sync);
    CHECK(decoded.wallpaper_generation == 7 && decoded.lockscreen_generation == 9);
    CHECK(decoded.wallpaper_day_path == config.wallpaper_day_path);
    CHECK(decoded.wallpaper_night_path == config.wallpaper_night_path);
    CHECK(decoded.location_mode == LocationMode::Manual);
    CHECK(decoded.sunrise_offset_minutes == -30 && decoded.sunset_offset_minutes == 45);

    decoded.lockscreen_sync = true;
    decoded.wallpaper_enabled = false;
    const auto normalized = encode_config(decoded);
    Config normalized_result;
    CHECK(decode_config(normalized.data(), normalized.size(), normalized_result));
    CHECK(!normalized_result.lockscreen_sync);
    CHECK(!decode_config(bytes.data(), bytes.size() - 1, normalized_result));
}

void test_state_round_trip() {
    State state;
    state.has_location = true;
    state.latitude = 39.9;
    state.longitude = 116.4;
    state.next_switch_utc = 1900000000;
    state.wallpaper.applied_key = L"w|1|light|day.png";
    state.wallpaper.last_success_utc = 123;
    state.lockscreen.failure_key = L"l|2|dark|night.png";
    state.lockscreen.error = L"blocked";
    state.lockscreen.retry_count = 2;
    state.lockscreen.next_retry_utc = 456;
    const auto bytes = encode_state(state);
    State decoded;
    CHECK(decode_state(bytes.data(), bytes.size(), decoded));
    CHECK(decoded.has_location && decoded.latitude == 39.9);
    CHECK(decoded.wallpaper.applied_key == state.wallpaper.applied_key);
    CHECK(decoded.wallpaper.last_success_utc == 123);
    CHECK(decoded.lockscreen.failure_key == state.lockscreen.failure_key);
    CHECK(decoded.lockscreen.error == L"blocked" && decoded.lockscreen.retry_count == 2);
}

void test_independent_effects_and_phase() {
    EffectState wallpaper_state;
    const std::int64_t now = 1000;
    auto plan = plan_effect(EffectKind::Wallpaper, false, 1, true, L"day.png",
                            wallpaper_state, now);
    CHECK(!plan.wanted && !plan.apply);
    plan = plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png",
                       wallpaper_state, now);
    CHECK(plan.wanted && plan.apply);
    record_effect_success(wallpaper_state, plan.key, now);
    const auto stable = plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png",
                                    wallpaper_state, now + 5);
    CHECK(!stable.apply);
    const auto night = plan_effect(EffectKind::Wallpaper, true, 1, false, L"night.png",
                                   wallpaper_state, now + 5);
    CHECK(night.apply && night.key != plan.key);
    const auto changed_image = plan_effect(EffectKind::Wallpaper, true, 1, true, L"new.png",
                                           wallpaper_state, now + 5);
    CHECK(changed_image.apply);

    EffectState lock_state;
    const auto lock_plan = plan_effect(EffectKind::Lockscreen, true, 1, true, L"day.png",
                                       lock_state, now);
    CHECK(lock_plan.apply && lock_plan.key != plan.key);
}

void test_retry_schedule() {
    EffectState state;
    const auto initial = plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png",
                                     state, 1000);
    record_effect_failure(state, initial.key, true, L"temporary", 1000);
    CHECK(state.retry_count == 1 && state.next_retry_utc == 1060);
    CHECK(!plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png", state, 1059).apply);
    CHECK(plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png", state, 1060).apply);
    record_effect_failure(state, initial.key, true, L"temporary", 1060);
    CHECK(state.retry_count == 2 && state.next_retry_utc == 1360);
    record_effect_failure(state, initial.key, true, L"temporary", 1360);
    CHECK(state.retry_count == 3 && state.next_retry_utc == 2260);
    CHECK(!plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png", state, 2259).apply);
    CHECK(plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png", state, 2260).apply);
    record_effect_failure(state, initial.key, true, L"temporary", 2260);
    CHECK(state.retry_count == 4 && state.next_retry_utc == 0);
    CHECK(!plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png", state, 99999).apply);

    record_effect_failure(state, initial.key, false, L"blocked", 99999);
    CHECK(state.next_retry_utc == 0);
    CHECK(!plan_effect(EffectKind::Wallpaper, true, 1, true, L"day.png", state, 200000).apply);
    const auto explicit_retry = plan_effect(EffectKind::Wallpaper, true, 2, true, L"day.png",
                                            state, 200000);
    CHECK(explicit_retry.apply);
    record_effect_success(state, explicit_retry.key, 200000);
    CHECK(state.error.empty() && state.retry_count == 0 && state.next_retry_utc == 0);
}

void test_protocol() {
    ApplyJob job;
    job.id = 55;
    job.light = true;
    job.wallpaper = {true, L"w|1|light|day.png", L"C:\\data\\day.png"};
    job.lockscreen = {false, L"", L""};
    std::vector<std::uint8_t> bytes;
    CHECK(encode_apply_job(job, bytes));
    ApplyJob decoded;
    CHECK(decode_apply_job(bytes.data(), bytes.size(), decoded));
    CHECK(decoded.id == 55 && decoded.light && decoded.wallpaper.wanted);
    CHECK(decoded.wallpaper.key == job.wallpaper.key);
    CHECK(!decoded.lockscreen.wanted);
    CHECK(!decode_apply_job(bytes.data(), bytes.size() - 1, decoded));

    ApplyResult result{ApplyCode::Ok, ApplyCode::AccessDenied};
    CHECK(encode_apply_result(job.id, result, bytes));
    std::uint64_t id = 0;
    ApplyResult decoded_result;
    CHECK(decode_apply_result(bytes.data(), bytes.size(), id, decoded_result));
    CHECK(id == 55 && decoded_result.wallpaper == ApplyCode::Ok);
    CHECK(decoded_result.lockscreen == ApplyCode::AccessDenied);
    CHECK(apply_result_transient(ApplyCode::SystemFailure));
    CHECK(!apply_result_transient(ApplyCode::AccessDenied));
}

} // namespace

int main() {
    test_snapshot_round_trip();
    test_state_round_trip();
    test_independent_effects_and_phase();
    test_retry_schedule();
    test_protocol();
    if (failures != 0) {
        std::cerr << failures << " checks failed\n";
        return 1;
    }
    std::cout << "appearance policy tests passed\n";
    return 0;
}
