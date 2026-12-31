#pragma once

#include "settings.h"

#include <cstdint>
#include <string>

namespace geodark {

enum class EffectKind { Wallpaper, Lockscreen };

struct EffectPlan {
    bool wanted = false;
    bool apply = false;
    std::wstring key;
    std::wstring path;
    std::int64_t next_wake_utc = 0;
};

std::wstring effect_target_key(EffectKind kind, std::uint64_t generation,
                               bool light, const std::wstring& path);
EffectPlan plan_effect(EffectKind kind, bool enabled, std::uint64_t generation,
                       bool light, const std::wstring& path,
                       const EffectState& state, std::int64_t now_utc);
void record_effect_success(EffectState& state, const std::wstring& key,
                           std::int64_t now_utc);
void record_effect_failure(EffectState& state, const std::wstring& key,
                           bool transient, std::wstring error,
                           std::int64_t now_utc);

} // namespace geodark
