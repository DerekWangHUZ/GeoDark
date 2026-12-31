#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include "appearance.h"
#include "apply_protocol.h"
#include "location.h"
#include "policy.h"
#include "settings.h"
#include "solar.h"

#include <winrt/Windows.Devices.Geolocation.h>

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <memory>
#include <string>
#include <vector>

namespace geodark {
namespace {

constexpr UINT network_changed_message = WM_APP + 2;
constexpr UINT access_result_message = WM_APP + 3;
constexpr std::int64_t location_interval_seconds = 6 * 3600;
constexpr std::int64_t day_seconds = 24 * 3600;
constexpr std::int64_t worker_timeout_seconds = 60;
constexpr std::int64_t unix_to_filetime_seconds = 11644473600LL;

bool same_effect(const EffectState& left, const EffectState& right) {
    return left.applied_key == right.applied_key &&
        left.failure_key == right.failure_key && left.error == right.error &&
        left.retry_count == right.retry_count &&
        left.next_retry_utc == right.next_retry_utc &&
        left.last_attempt_utc == right.last_attempt_utc &&
        left.last_success_utc == right.last_success_utc;
}

std::wstring failure_text(EffectKind kind, ApplyCode code) {
    const std::wstring target = kind == EffectKind::Wallpaper ? L"桌面背景" : L"锁屏图片";
    switch (code) {
    case ApplyCode::MissingFile:
        return target + L"文件不存在或已被移走，请重新选择图片。";
    case ApplyCode::InvalidImage:
        return target + L"不是有效的静态 JPEG、PNG 或 BMP 文件，请重新选择。";
    case ApplyCode::AccessDenied:
        return target + L"被 Windows 或组织策略阻止；GeoDark 不会绕过限制，其他外观功能仍可继续。";
    case ApplyCode::SystemFailure:
        return target + L"暂时无法写入 Windows 个性化设置，稍后会自动重试。";
    default:
        return target + L"没有得到执行结果。";
    }
}

void mark_exhausted(EffectState& state, EffectKind kind) {
    if (state.next_retry_utc == 0 && state.retry_count >= 4)
        state.error = (kind == EffectKind::Wallpaper ? L"桌面背景" : L"锁屏图片") +
            std::wstring(L"连续尝试未成功，自动重试已暂停；请点击重试、重新保存或恢复运行。");
}

class CoreApp {
public:
    explicit CoreApp(HINSTANCE instance) : instance_(instance) {}

    int run() {
        mutex_ = CreateMutexW(nullptr, TRUE, core_mutex_name);
        if (!mutex_) return 1;
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            CloseHandle(mutex_);
            mutex_ = nullptr;
            return 0;
        }
        config_ = load_config();
        state_ = load_state();
        last_saved_state_ = state_;
        override_command_sequence_ = load_override_command().sequence;
        persisted_known_ = state_initialized();
        persisted_expected_light_ = state_.expected_light;

        WNDCLASSW klass{};
        klass.lpfnWndProc = &CoreApp::window_proc;
        klass.hInstance = instance_;
        klass.lpszClassName = L"GeoDarkCoreWindow";
        if (!RegisterClassW(&klass)) return 1;
        window_ = CreateWindowExW(0, klass.lpszClassName, L"GeoDark", WS_OVERLAPPED,
                                  0, 0, 0, 0, nullptr, nullptr, instance_, this);
        if (!window_) return 1;

        timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
        config_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        theme_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        refresh_event_ = CreateEventW(nullptr, FALSE, FALSE, refresh_event_name);
        manual_event_ = CreateEventW(nullptr, FALSE, FALSE, manual_event_name);
        if (!timer_ || !config_event_ || !theme_event_ || !refresh_event_ || !manual_event_)
            return 1;

        RegCreateKeyExW(HKEY_CURRENT_USER, config_key, 0, nullptr, 0,
                        KEY_NOTIFY, nullptr, &config_registry_, nullptr);
        RegCreateKeyExW(HKEY_CURRENT_USER, theme_key, 0, nullptr, 0,
                        KEY_NOTIFY, nullptr, &theme_registry_, nullptr);
        arm_registry(config_registry_, config_event_);
        arm_registry(theme_registry_, theme_event_);
        NotifyIpInterfaceChange(AF_UNSPEC, &CoreApp::network_callback,
                                this, FALSE, &network_notification_);

        reconcile();
        if (has_automation(config_) && config_.location_mode == LocationMode::Windows)
            request_location();
        schedule_timer();

        while (running_) {
            HANDLE handles[6] = {timer_, config_event_, theme_event_, refresh_event_, manual_event_};
            DWORD count = 5;
            if (worker_process_) handles[count++] = worker_process_;
            const DWORD result = MsgWaitForMultipleObjectsEx(count, handles, INFINITE,
                                                              QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (result == WAIT_OBJECT_0) {
                on_timer();
            } else if (result == WAIT_OBJECT_0 + 1) {
                ResetEvent(config_event_);
                arm_registry(config_registry_, config_event_);
                reload_config();
            } else if (result == WAIT_OBJECT_0 + 2) {
                ResetEvent(theme_event_);
                arm_registry(theme_registry_, theme_event_);
                reconcile();
                schedule_timer();
            } else if (result == WAIT_OBJECT_0 + 3) {
                request_location();
                schedule_timer();
            } else if (result == WAIT_OBJECT_0 + 4) {
                consume_override_command();
                reconcile();
                schedule_timer();
            } else if (worker_process_ && result == WAIT_OBJECT_0 + 5) {
                finish_worker(false);
                reconcile();
                schedule_timer();
            } else if (result == WAIT_OBJECT_0 + count) {
                MSG message{};
                while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                    if (message.message == WM_QUIT) { running_ = false; break; }
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            } else {
                running_ = false;
            }
        }

        if (worker_process_) {
            TerminateProcess(worker_process_, ERROR_PROCESS_ABORTED);
            WaitForSingleObject(worker_process_, 2000);
            close_worker();
        }
        if (network_notification_) CancelMibChangeNotify2(network_notification_);
        if (config_registry_) RegCloseKey(config_registry_);
        if (theme_registry_) RegCloseKey(theme_registry_);
        if (window_) DestroyWindow(window_);
        if (timer_) CloseHandle(timer_);
        if (config_event_) CloseHandle(config_event_);
        if (theme_event_) CloseHandle(theme_event_);
        if (refresh_event_) CloseHandle(refresh_event_);
        if (manual_event_) CloseHandle(manual_event_);
        if (mutex_) { ReleaseMutex(mutex_); CloseHandle(mutex_); }
        return 0;
    }

private:
    static void arm_registry(HKEY key, HANDLE event) {
        if (key && event)
            RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, event, TRUE);
    }

    static bool same_state(const State& left, const State& right) {
        return left.has_location == right.has_location &&
            left.latitude == right.latitude && left.longitude == right.longitude &&
            left.accuracy_meters == right.accuracy_meters &&
            left.location_utc == right.location_utc &&
            left.last_attempt_utc == right.last_attempt_utc &&
            left.active_source == right.active_source &&
            left.location_error == right.location_error &&
            left.theme_error == right.theme_error &&
            left.expected_light == right.expected_light &&
            left.next_switch_utc == right.next_switch_utc &&
            left.next_sunrise_utc == right.next_sunrise_utc &&
            left.next_sunset_utc == right.next_sunset_utc && left.polar == right.polar &&
            left.override_active == right.override_active &&
            left.override_phase_light == right.override_phase_light &&
            left.override_until_utc == right.override_until_utc &&
            same_effect(left.wallpaper, right.wallpaper) &&
            same_effect(left.lockscreen, right.lockscreen);
    }

    void persist_state() {
        if (!same_state(state_, last_saved_state_) && save_state(state_))
            last_saved_state_ = state_;
    }

    static void WINAPI network_callback(void* context, PMIB_IPINTERFACE_ROW,
                                        MIB_NOTIFICATION_TYPE) {
        auto* app = static_cast<CoreApp*>(context);
        if (app->window_) PostMessageW(app->window_, network_changed_message, 0, 0);
    }

    static LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_NCCREATE) {
            const auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(window, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* app = reinterpret_cast<CoreApp*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!app) return DefWindowProcW(window, message, wp, lp);
        switch (message) {
        case WM_POWERBROADCAST:
            if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
                const auto now = utc_now();
                if (now - app->last_resume_utc_ < 60) return TRUE;
                app->last_resume_utc_ = now;
                allow_retry_after_resume(app->state_);
                app->reconcile();
                app->request_location();
                app->schedule_timer();
            }
            return TRUE;
        case WM_TIMECHANGE:
        case WM_SETTINGCHANGE:
            app->reconcile();
            app->schedule_timer();
            return 0;
        case network_changed_message:
            if (has_automation(app->config_) &&
                app->config_.location_mode == LocationMode::Windows && app->network_due_ == 0) {
                const auto now = utc_now();
                const auto minimum_gap = app->state_.has_location ? 15 * 60 : 60;
                app->network_due_ = std::max(now + 30,
                                             app->state_.last_attempt_utc + minimum_gap);
                app->schedule_timer();
            }
            return 0;
        case location_result_message: {
            std::unique_ptr<LocationResult> result(reinterpret_cast<LocationResult*>(lp));
            app->requester_.finish();
            if (!result) return 0;
            if (result->success) {
                app->state_.has_location = true;
                app->state_.latitude = result->latitude;
                app->state_.longitude = result->longitude;
                app->state_.accuracy_meters = result->accuracy_meters;
                app->state_.location_utc = utc_now();
                app->state_.active_source = LocationSource::Windows;
                app->state_.location_error.clear();
            } else {
                app->state_.location_error = result->error.empty()
                    ? L"Windows 定位不可用，请检查系统定位权限" : result->error;
                app->state_.active_source = app->state_.has_location
                    ? LocationSource::Cached : LocationSource::None;
            }
            app->reconcile();
            if (app->retry_after_inflight_) {
                app->retry_after_inflight_ = false;
                app->request_location();
            }
            app->schedule_timer();
            return 0;
        }
        case WM_DESTROY:
            app->running_ = false;
            return 0;
        default:
            return DefWindowProcW(window, message, wp, lp);
        }
    }

    static void allow_retry_after_resume(State& state) {
        for (EffectState* effect : {&state.wallpaper, &state.lockscreen}) {
            if (!effect->failure_key.empty()) {
                effect->failure_key.clear();
                effect->retry_count = 0;
                effect->next_retry_utc = 0;
            }
        }
    }

    void reload_config() {
        const Config previous = config_;
        config_ = load_config();
        if (!previous.auto_theme_enabled && config_.auto_theme_enabled) {
            // Explicitly enabling the theme is a fresh request and must not be
            // mistaken for a user override made while theme automation was off.
            state_.override_active = false;
            state_.override_phase_light = false;
            state_.override_until_utc = 0;
            last_applied_light_ = -1;
            persisted_known_ = false;
        }
        if (!config_.auto_theme_enabled) {
            state_.override_active = false;
            state_.theme_error.clear();
        }
        reconcile();
        const bool location_needed = has_automation(config_) &&
            config_.location_mode == LocationMode::Windows;
        const bool location_became_needed = location_needed &&
            (!has_automation(previous) || previous.location_mode != LocationMode::Windows);
        if (location_became_needed) request_location();
        schedule_timer();
    }

    void request_location() {
        if (!has_automation(config_) || config_.location_mode != LocationMode::Windows) return;
        if (requester_.active()) {
            retry_after_inflight_ = true;
            return;
        }
        state_.last_attempt_utc = utc_now();
        next_location_due_ = state_.last_attempt_utc + location_interval_seconds;
        network_due_ = 0;
        std::wstring error;
        if (!requester_.start(window_, error)) {
            state_.location_error = error;
            state_.active_source = state_.has_location
                ? LocationSource::Cached : LocationSource::None;
            reconcile();
        } else {
            persist_state();
        }
    }

    void on_timer() {
        const auto now = utc_now();
        if (worker_process_ && worker_due_ > 0 && now >= worker_due_) {
            finish_worker(true);
        }
        if (has_automation(config_) && config_.location_mode == LocationMode::Windows &&
            (now >= next_location_due_ || (network_due_ > 0 && now >= network_due_)))
            request_location();
        reconcile();
        schedule_timer();
    }

    double active_latitude() const {
        return config_.location_mode == LocationMode::Manual
            ? config_.manual_latitude : state_.latitude;
    }

    double active_longitude() const {
        return config_.location_mode == LocationMode::Manual
            ? config_.manual_longitude : state_.longitude;
    }

    void reconcile() {
        const auto now = utc_now();
        const bool manual = config_.location_mode == LocationMode::Manual;
        const bool location_available = manual ? config_.has_manual_coordinates : state_.has_location;
        if (!config_.auto_theme_enabled) state_.override_active = false;
        if (!config_.wallpaper_enabled) state_.wallpaper = {};
        if (!config_.wallpaper_enabled || !config_.lockscreen_sync) state_.lockscreen = {};
        if (manual && location_available) state_.location_error.clear();
        state_.active_source = !location_available ? LocationSource::None
            : manual ? LocationSource::Manual
            : state_.active_source == LocationSource::Windows && state_.location_utc >= now - 60
                ? LocationSource::Windows : LocationSource::Cached;
        if (!location_available) {
            state_.next_switch_utc = 0;
            state_.next_sunrise_utc = 0;
            state_.next_sunset_utc = 0;
            if (has_automation(config_) && state_.location_error.empty())
                state_.location_error = L"尚无可用位置，请授权定位或输入经纬度";
            persist_state();
            return;
        }

        const SolarSchedule schedule = calculate_solar_schedule(
            now, active_latitude(), active_longitude(),
            config_.sunrise_offset_minutes, config_.sunset_offset_minutes);
        state_.expected_light = schedule.light_now;
        state_.next_switch_utc = schedule.next_switch_utc;
        state_.next_sunrise_utc = schedule.next_sunrise_utc;
        state_.next_sunset_utc = schedule.next_sunset_utc;
        state_.polar = schedule.polar;
        bool external_change = false;
        if (config_.auto_theme_enabled && !state_.override_active) {
            const ThemeValues actual = read_theme();
            external_change = external_theme_change(
                {actual.apps, actual.system}, last_applied_light_, persisted_known_,
                persisted_expected_light_, schedule.light_now, schedule.polar);
        }
        const ThemeDecision decision = decide_theme(
            config_.auto_theme_enabled, schedule.light_now, now, schedule.next_switch_utc,
            {state_.override_active, state_.override_phase_light, state_.override_until_utc},
            external_change);
        state_.override_active = decision.manual_override.active;
        state_.override_phase_light = decision.manual_override.baseline_light;
        state_.override_until_utc = decision.manual_override.until_utc;
        if (decision.apply) {
            last_applied_light_ = schedule.light_now ? 1 : 0;
            if (!apply_theme(schedule.light_now))
                state_.theme_error = L"无法写入或刷新 Windows 主题";
            else state_.theme_error.clear();
        }

        if (!worker_process_) {
            const EffectPlan wallpaper_plan = current_plan(EffectKind::Wallpaper, now);
            const EffectPlan lockscreen_plan = current_plan(EffectKind::Lockscreen, now);
            if (wallpaper_plan.apply || lockscreen_plan.apply) {
                if (GetShellWindow()) {
                    shell_wait_attempts_ = 0;
                    shell_wait_until_ = 0;
                    launch_worker(wallpaper_plan, lockscreen_plan, now);
                } else if (shell_wait_attempts_ < 3) {
                    // Logon tasks can run just before the shell is ready. Wait at
                    // three bounded intervals instead of polling; after that let
                    // the worker report the real system result and enter normal retry.
                    ++shell_wait_attempts_;
                    shell_wait_until_ = now + 5;
                } else {
                    shell_wait_until_ = 0;
                    launch_worker(wallpaper_plan, lockscreen_plan, now);
                }
            }
        }
        persist_state();
    }

    EffectPlan current_plan(EffectKind kind, std::int64_t now) const {
        if (kind == EffectKind::Wallpaper) {
            const std::wstring& path = state_.expected_light
                ? config_.wallpaper_day_path : config_.wallpaper_night_path;
            return plan_effect(kind, config_.wallpaper_enabled,
                               config_.wallpaper_generation, state_.expected_light,
                               path, state_.wallpaper, now);
        }
        const std::wstring& path = state_.expected_light
            ? config_.wallpaper_day_path : config_.wallpaper_night_path;
        return plan_effect(kind, config_.wallpaper_enabled && config_.lockscreen_sync,
                           config_.lockscreen_generation, state_.expected_light,
                           path, state_.lockscreen, now);
    }

    std::wstring current_key(EffectKind kind) const {
        if (kind == EffectKind::Wallpaper) {
            if (!config_.wallpaper_enabled) return {};
            const std::wstring& path = state_.expected_light
                ? config_.wallpaper_day_path : config_.wallpaper_night_path;
            return effect_target_key(kind, config_.wallpaper_generation,
                                     state_.expected_light, path);
        }
        if (!config_.wallpaper_enabled || !config_.lockscreen_sync) return {};
        const std::wstring& path = state_.expected_light
            ? config_.wallpaper_day_path : config_.wallpaper_night_path;
        return effect_target_key(kind, config_.lockscreen_generation,
                                 state_.expected_light, path);
    }

    void launch_worker(const EffectPlan& wallpaper, const EffectPlan& lockscreen,
                       std::int64_t now) {
        ApplyJob job;
        job.id = ++worker_sequence_;
        job.light = state_.expected_light;
        job.wallpaper = {wallpaper.apply, wallpaper.key, wallpaper.path};
        job.lockscreen = {lockscreen.apply, lockscreen.key, lockscreen.path};
        std::vector<std::uint8_t> request;
        if (!encode_apply_job(job, request)) {
            record_launch_failure(wallpaper, lockscreen, now);
            return;
        }

        SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
        HANDLE job_read = nullptr, job_write = nullptr;
        HANDLE result_read = nullptr, result_write = nullptr;
        if (!CreatePipe(&job_read, &job_write, &security, 64 * 1024) ||
            !CreatePipe(&result_read, &result_write, &security, 4096)) {
            if (job_read) CloseHandle(job_read);
            if (job_write) CloseHandle(job_write);
            if (result_read) CloseHandle(result_read);
            if (result_write) CloseHandle(result_write);
            record_launch_failure(wallpaper, lockscreen, now);
            return;
        }
        SetHandleInformation(job_write, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(result_read, HANDLE_FLAG_INHERIT, 0);

        const std::wstring executable = module_directory() + L"\\GeoDark.Apply.exe";
        wchar_t handle_arguments[80];
        swprintf_s(handle_arguments, L" %llx %llx",
                   static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(job_read)),
                   static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(result_write)));
        std::wstring command = L"\"" + executable + L"\"" + handle_arguments;
        STARTUPINFOW startup{sizeof(startup)};
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = job_read;
        startup.hStdOutput = result_write;
        startup.hStdError = result_write;
        PROCESS_INFORMATION process{};
        const BOOL created = CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr,
                                            TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                                            &startup, &process);
        CloseHandle(job_read);
        CloseHandle(result_write);
        if (!created) {
            CloseHandle(job_write);
            CloseHandle(result_read);
            record_launch_failure(wallpaper, lockscreen, now);
            return;
        }
        DWORD written = 0;
        const BOOL sent = WriteFile(job_write, request.data(),
                                    static_cast<DWORD>(request.size()), &written, nullptr) &&
            written == request.size();
        CloseHandle(job_write);
        CloseHandle(process.hThread);
        if (!sent) {
            TerminateProcess(process.hProcess, ERROR_WRITE_FAULT);
            WaitForSingleObject(process.hProcess, 2000);
            CloseHandle(process.hProcess);
            CloseHandle(result_read);
            record_launch_failure(wallpaper, lockscreen, now);
            return;
        }
        worker_process_ = process.hProcess;
        worker_result_ = result_read;
        worker_id_ = job.id;
        worker_due_ = now + worker_timeout_seconds;
        worker_wallpaper_key_ = wallpaper.apply ? wallpaper.key : L"";
        worker_lockscreen_key_ = lockscreen.apply ? lockscreen.key : L"";
    }

    void record_launch_failure(const EffectPlan& wallpaper, const EffectPlan& lockscreen,
                               std::int64_t now) {
        if (wallpaper.apply) {
            record_effect_failure(state_.wallpaper, wallpaper.key, true,
                                  failure_text(EffectKind::Wallpaper, ApplyCode::SystemFailure), now);
            mark_exhausted(state_.wallpaper, EffectKind::Wallpaper);
        }
        if (lockscreen.apply) {
            record_effect_failure(state_.lockscreen, lockscreen.key, true,
                                  failure_text(EffectKind::Lockscreen, ApplyCode::SystemFailure), now);
            mark_exhausted(state_.lockscreen, EffectKind::Lockscreen);
        }
    }

    void finish_worker(bool timeout) {
        if (!worker_process_) return;
        if (timeout) {
            TerminateProcess(worker_process_, ERROR_TIMEOUT);
            WaitForSingleObject(worker_process_, 2000);
        }
        std::vector<std::uint8_t> response;
        std::uint8_t buffer[1024];
        for (;;) {
            DWORD read = 0;
            if (!ReadFile(worker_result_, buffer, sizeof(buffer), &read, nullptr) || read == 0) break;
            if (response.size() + read > 64 * 1024) break;
            response.insert(response.end(), buffer, buffer + read);
        }
        DWORD exit_code = 0;
        GetExitCodeProcess(worker_process_, &exit_code);
        std::uint64_t id = 0;
        ApplyResult result;
        const bool valid = !timeout && exit_code == 0 &&
            decode_apply_result(response.data(), response.size(), id, result) &&
            id == worker_id_;
        const auto now = utc_now();
        const std::wstring wallpaper_key = current_key(EffectKind::Wallpaper);
        const std::wstring lockscreen_key = current_key(EffectKind::Lockscreen);
        if (!worker_wallpaper_key_.empty() && worker_wallpaper_key_ == wallpaper_key) {
            const ApplyCode code = valid ? result.wallpaper : ApplyCode::SystemFailure;
            if (code == ApplyCode::Ok)
                record_effect_success(state_.wallpaper, worker_wallpaper_key_, now);
            else {
                record_effect_failure(state_.wallpaper, worker_wallpaper_key_,
                                      apply_result_transient(code) || !valid,
                                      failure_text(EffectKind::Wallpaper, code), now);
                if (apply_result_transient(code) || !valid)
                    mark_exhausted(state_.wallpaper, EffectKind::Wallpaper);
            }
        }
        if (!worker_lockscreen_key_.empty() && worker_lockscreen_key_ == lockscreen_key) {
            const ApplyCode code = valid ? result.lockscreen : ApplyCode::SystemFailure;
            if (code == ApplyCode::Ok)
                record_effect_success(state_.lockscreen, worker_lockscreen_key_, now);
            else {
                record_effect_failure(state_.lockscreen, worker_lockscreen_key_,
                                      apply_result_transient(code) || !valid,
                                      failure_text(EffectKind::Lockscreen, code), now);
                if (apply_result_transient(code) || !valid)
                    mark_exhausted(state_.lockscreen, EffectKind::Lockscreen);
            }
        }
        close_worker();
    }

    void close_worker() {
        if (worker_result_) CloseHandle(worker_result_);
        if (worker_process_) CloseHandle(worker_process_);
        worker_result_ = nullptr;
        worker_process_ = nullptr;
        worker_due_ = 0;
        worker_wallpaper_key_.clear();
        worker_lockscreen_key_.clear();
    }

    void consume_override_command() {
        const OverrideCommand command = load_override_command();
        if (command.sequence <= override_command_sequence_) return;
        override_command_sequence_ = command.sequence;
        if (!command.lock) {
            state_.override_active = false;
            state_.override_phase_light = false;
            state_.override_until_utc = 0;
            return;
        }
        if (!config_.auto_theme_enabled) return;
        if (config_.location_mode == LocationMode::Manual && !config_.has_manual_coordinates) return;
        const auto now = utc_now();
        std::int64_t until = command.until_utc;
        bool phase_light = state_.expected_light;
        if (until <= now) {
            const SolarSchedule schedule = calculate_solar_schedule(
                now, active_latitude(), active_longitude(),
                config_.sunrise_offset_minutes, config_.sunset_offset_minutes);
            until = schedule.next_switch_utc;
            phase_light = schedule.light_now;
        }
        state_.override_active = true;
        state_.override_phase_light = phase_light;
        state_.override_until_utc = until;
    }

    void schedule_timer() {
        if (!timer_) return;
        const auto now = utc_now();
        std::int64_t next = now + day_seconds;
        if (has_automation(config_) && state_.next_switch_utc > now)
            next = std::min(next, state_.next_switch_utc);
        if (has_automation(config_) && config_.location_mode == LocationMode::Windows) {
            if (next_location_due_ > now) next = std::min(next, next_location_due_);
            if (network_due_ > now) next = std::min(next, network_due_);
        }
        if (worker_process_ && worker_due_ > now) next = std::min(next, worker_due_);
        if (!worker_process_ && shell_wait_until_ > now)
            next = std::min(next, shell_wait_until_);
        const bool location_available = config_.location_mode == LocationMode::Manual
            ? config_.has_manual_coordinates : state_.has_location;
        if (!worker_process_ && location_available) {
            const EffectPlan wallpaper = current_plan(EffectKind::Wallpaper, now);
            const EffectPlan lockscreen = current_plan(EffectKind::Lockscreen, now);
            if (wallpaper.next_wake_utc > now)
                next = std::min(next, wallpaper.next_wake_utc);
            if (lockscreen.next_wake_utc > now)
                next = std::min(next, lockscreen.next_wake_utc);
        }
        if (next <= now) next = now + 1;
        const ULONGLONG ticks = static_cast<ULONGLONG>(next + unix_to_filetime_seconds) * 10000000ULL;
        LARGE_INTEGER due{};
        due.QuadPart = static_cast<LONGLONG>(ticks);
        SetWaitableTimerEx(timer_, &due, 0, nullptr, nullptr, nullptr, 1000);
    }

    HINSTANCE instance_;
    HWND window_ = nullptr;
    HANDLE mutex_ = nullptr;
    HANDLE timer_ = nullptr;
    HANDLE config_event_ = nullptr;
    HANDLE theme_event_ = nullptr;
    HANDLE refresh_event_ = nullptr;
    HANDLE manual_event_ = nullptr;
    HKEY config_registry_ = nullptr;
    HKEY theme_registry_ = nullptr;
    HANDLE network_notification_ = nullptr;
    LocationRequester requester_;
    Config config_;
    State state_;
    State last_saved_state_;
    bool running_ = true;
    bool retry_after_inflight_ = false;
    int last_applied_light_ = -1;
    bool persisted_known_ = false;
    bool persisted_expected_light_ = false;
    std::int64_t override_command_sequence_ = 0;
    std::int64_t next_location_due_ = 0;
    std::int64_t network_due_ = 0;
    std::int64_t last_resume_utc_ = 0;
    HANDLE worker_process_ = nullptr;
    HANDLE worker_result_ = nullptr;
    std::uint64_t worker_sequence_ = 0;
    std::uint64_t worker_id_ = 0;
    std::int64_t worker_due_ = 0;
    std::int64_t shell_wait_until_ = 0;
    int shell_wait_attempts_ = 0;
    std::wstring worker_wallpaper_key_;
    std::wstring worker_lockscreen_key_;
};

struct AuthorizeWindow {
    HWND window = nullptr;
    HWND button = nullptr;
    winrt::Windows::Foundation::IAsyncOperation<
        winrt::Windows::Devices::Geolocation::GeolocationAccessStatus> operation{nullptr};

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp) {
        if (message == WM_NCCREATE) {
            auto* self = reinterpret_cast<AuthorizeWindow*>(
                reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->window = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        auto* self = reinterpret_cast<AuthorizeWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) return DefWindowProcW(window, message, wp, lp);
        switch (message) {
        case WM_CREATE:
            CreateWindowW(L"STATIC", L"GeoDark 需要 Windows 定位权限。", WS_CHILD | WS_VISIBLE,
                          20, 20, 300, 26, window, nullptr, nullptr, nullptr);
            self->button = CreateWindowW(L"BUTTON", L"请求定位权限", WS_CHILD | WS_VISIBLE,
                                         20, 65, 160, 32, window, reinterpret_cast<HMENU>(1),
                                         nullptr, nullptr);
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == 1) {
                EnableWindow(self->button, FALSE);
                try {
                    self->operation = winrt::Windows::Devices::Geolocation::
                        Geolocator::RequestAccessAsync();
                    self->operation.Completed([window](auto const& operation,
                        winrt::Windows::Foundation::AsyncStatus status) {
                        int allowed = 0;
                        try {
                            allowed = status == winrt::Windows::Foundation::AsyncStatus::Completed &&
                                operation.GetResults() == winrt::Windows::Devices::Geolocation::
                                    GeolocationAccessStatus::Allowed;
                        } catch (...) {}
                        PostMessageW(window, access_result_message, allowed, 0);
                    });
                } catch (...) {
                    PostMessageW(window, access_result_message, 0, 0);
                }
            }
            return 0;
        case access_result_message:
            if (wp) {
                signal_location_refresh();
                MessageBoxW(window, L"定位授权已完成。GeoDark 将重新获取位置。",
                            L"GeoDark", MB_OK | MB_ICONINFORMATION);
            } else {
                MessageBoxW(window, L"无法取得定位权限。请在 Windows 设置中允许桌面应用使用位置，或在 GeoDarkUI 中输入经纬度。",
                            L"GeoDark", MB_OK | MB_ICONWARNING);
            }
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(window, message, wp, lp);
        }
    }
};

int run_authorizer(HINSTANCE instance) {
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    WNDCLASSW klass{};
    klass.lpfnWndProc = &AuthorizeWindow::procedure;
    klass.hInstance = instance;
    klass.lpszClassName = L"GeoDarkAuthorizeWindow";
    klass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&klass);
    AuthorizeWindow self;
    HWND window = CreateWindowExW(WS_EX_APPWINDOW, klass.lpszClassName, L"GeoDark 定位授权",
                                   WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                                   CW_USEDEFAULT, CW_USEDEFAULT, 360, 155,
                                   nullptr, nullptr, instance, &self);
    if (!window) return 1;
    ShowWindow(window, SW_SHOW);
    UpdateWindow(window);
    SetForegroundWindow(window);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}

} // namespace
} // namespace geodark

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR command, int) {
    if (command && wcscmp(command, L"--authorize-location") == 0)
        return geodark::run_authorizer(instance);
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    geodark::CoreApp app(instance);
    return app.run();
}
