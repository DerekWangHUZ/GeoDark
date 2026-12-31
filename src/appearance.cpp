#include "appearance.h"

#include <utility>

namespace geodark {
namespace {

constexpr std::int64_t retry_delays[] = {60, 300, 900};

bool same_attempt(const EffectState& state, const std::wstring& key) {
    return !key.empty() && state.failure_key == key && state.applied_key != key;
}

} // namespace

std::wstring effect_target_key(EffectKind kind, std::uint64_t generation,
                               bool light, const std::wstring& path) {
    return std::wstring(kind == EffectKind::Wallpaper ? L"w|" : L"l|") +
        std::to_wstring(generation) + (light ? L"|light|" : L"|dark|") + path;
}

EffectPlan plan_effect(EffectKind kind, bool enabled, std::uint64_t generation,
                       bool light, const std::wstring& path,
                       const EffectState& state, std::int64_t now_utc) {
    EffectPlan plan;
    if (!enabled || path.empty()) return plan;
    plan.wanted = true;
    plan.path = path;
    plan.key = effect_target_key(kind, generation, light, path);
    // The key contains the phase, selected image and an explicit user-triggered
    // generation. A matching success therefore means "leave this phase alone".
    if (state.applied_key == plan.key) return plan;
    if (!same_attempt(state, plan.key)) {
        plan.apply = true;
        return plan;
    }
    // A zero retry time means the target was blocked or exhausted its three
    // delayed retries. Otherwise count still allows the attempt scheduled at
    // this timestamp, including the third retry fifteen minutes after failure.
    if (state.next_retry_utc == 0) return plan;
    if (now_utc >= state.next_retry_utc) {
        plan.apply = true;
    } else {
        plan.next_wake_utc = state.next_retry_utc;
    }
    return plan;
}

void record_effect_success(EffectState& state, const std::wstring& key,
                           std::int64_t now_utc) {
    state.applied_key = key;
    state.failure_key.clear();
    state.error.clear();
    state.retry_count = 0;
    state.next_retry_utc = 0;
    state.last_attempt_utc = now_utc;
    state.last_success_utc = now_utc;
}

void record_effect_failure(EffectState& state, const std::wstring& key,
                           bool transient, std::wstring error,
                           std::int64_t now_utc) {
    const int previous = same_attempt(state, key) ? state.retry_count : 0;
    state.failure_key = key;
    state.error = std::move(error);
    state.last_attempt_utc = now_utc;
    if (!transient) {
        state.retry_count = static_cast<int>(std::size(retry_delays));
        state.next_retry_utc = 0;
        return;
    }
    state.retry_count = previous + 1;
    state.next_retry_utc = state.retry_count <= static_cast<int>(std::size(retry_delays))
        ? now_utc + retry_delays[state.retry_count - 1] : 0;
}

} // namespace geodark
