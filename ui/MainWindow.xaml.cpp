#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "image_store.h"
#include "settings.h"

using namespace winrt;
using namespace Microsoft::UI;
using namespace Microsoft::UI::Dispatching;
using namespace Microsoft::UI::Windowing;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Windows::Foundation;
using namespace Windows::Graphics;
using namespace Windows::System;

namespace winrt::GeoDarkUI::implementation
{
    namespace
    {
        Windows::UI::Color MakeColor(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
        {
            return ColorHelper::FromArgb(a, r, g, b);
        }

        SolidColorBrush MakeBrush(uint8_t a, uint8_t r, uint8_t g, uint8_t b)
        {
            return SolidColorBrush(MakeColor(a, r, g, b));
        }

        std::wstring FormatFixed(double value, int precision)
        {
            std::wstringstream stream;
            stream << std::fixed << std::setprecision(precision) << value;
            return stream.str();
        }

        std::wstring FormatThemeLabel(int value)
        {
            if (value == 1) return L"浅色";
            if (value == 0) return L"深色";
            return L"未知";
        }

        std::wstring ToLowerW(std::wstring text)
        {
            for (auto& ch : text) ch = static_cast<wchar_t>(towlower(ch));
            return text;
        }

        std::wstring SelectedImageName(const std::wstring& path)
        {
            const auto slash = path.find_last_of(L"\\/");
            return slash == std::wstring::npos ? path : path.substr(slash + 1);
        }

        constexpr wchar_t codeberg_repository_url[] =
            L"https://codeberg.org/DerekWangHUZ/GeoDark";
        constexpr wchar_t github_repository_url[] =
            L"https://github.com/DerekWangHUZ/GeoDark";

        bool HasReliableLocation(const geodark::Config& config, const geodark::State& state)
        {
            return config.location_mode == geodark::LocationMode::Manual
                ? config.has_manual_coordinates : state.has_location;
        }
    }

    MainWindow::MainWindow() : MainWindow(false) {}

    MainWindow::MainWindow(bool startInGeneral) : startInGeneral_(startInGeneral)
    {
        InitializeComponent();
        ConfigureWindow();

        pollTimer_ = DispatcherQueue().CreateTimer();
        pollTimer_.Interval(std::chrono::seconds(3));
        pollTimer_.Tick([this](auto&&, auto&&) { RefreshCurrentPage(); });

        toastTimer_ = DispatcherQueue().CreateTimer();
        toastTimer_.Interval(std::chrono::milliseconds(3500));
        toastTimer_.IsRepeating(false);
        toastTimer_.Tick([this](auto&&, auto&&) { NotificationBar().IsOpen(false); });

        LoadAppearanceFromConfig();
        SwitchPage(InitialPage());
        UpdatePollTimer();
        RefreshCurrentPage();

        Closed([this](auto&&, auto&&) {
            if (pollTimer_) pollTimer_.Stop();
            if (toastTimer_) toastTimer_.Stop();
        });
    }

    void MainWindow::ConfigureWindow()
    {
        Title(L"GeoDark");

        auto windowNative = this->try_as<::IWindowNative>();
        if (windowNative) windowNative->get_WindowHandle(&hwnd_);

        ExtendsContentIntoTitleBar(true);
        SetTitleBar(AppTitleBar());

        const std::wstring pngPath = geodark::module_directory() + L"\\icon.png";
        if (GetFileAttributesW(pngPath.c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            std::wstring uriPath = pngPath;
            std::replace(uriPath.begin(), uriPath.end(), L'\\', L'/');
            BitmapImage bitmap(Uri(L"file:///" + uriPath));
            TitleBarIcon().Source(bitmap);
            AboutIcon().Source(bitmap);
        }
        auto load_brand_logo = [](const std::wstring& path, Image const& target) {
            if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return;
            std::wstring uriPath = path;
            std::replace(uriPath.begin(), uriPath.end(), L'\\', L'/');
            target.Source(SvgImageSource(Uri(L"file:///" + uriPath)));
        };
        const std::wstring brandDirectory = geodark::module_directory() + L"\\Assets\\Brand\\";
        load_brand_logo(brandDirectory + L"codeberg-logo.svg", ImgCodebergLogo());
        load_brand_logo(brandDirectory + L"github-mark.svg", ImgGithubLogo());

        if (auto appWindow = AppWindow())
        {
            const std::wstring iconPath = geodark::module_directory() + L"\\geodark.ico";
            if (GetFileAttributesW(iconPath.c_str()) != INVALID_FILE_ATTRIBUTES)
                appWindow.SetIcon(iconPath);

            const UINT dpi = hwnd_ ? GetDpiForWindow(hwnd_) : 96;
            const int width = MulDiv(1040, dpi == 0 ? 96 : dpi, 96);
            const int height = MulDiv(720, dpi == 0 ? 96 : dpi, 96);
            appWindow.Resize(SizeInt32{ width, height });
            if (auto displayArea = DisplayArea::GetFromWindowId(appWindow.Id(), DisplayAreaFallback::Primary))
            {
                const auto workArea = displayArea.WorkArea();
                appWindow.Move(PointInt32{
                    workArea.X + (workArea.Width - width) / 2,
                    workArea.Y + (workArea.Height - height) / 2 });
            }

            appWindow.Changed([this](Microsoft::UI::Windowing::AppWindow const& sender,
                                     Microsoft::UI::Windowing::AppWindowChangedEventArgs const& args) {
                if (!args.DidPresenterChange()) return;
                if (auto presenter = sender.Presenter().try_as<OverlappedPresenter>())
                {
                    windowMinimized_ = presenter.State() == OverlappedPresenterState::Minimized;
                    UpdatePollTimer();
                    if (!windowMinimized_) RefreshCurrentPage();
                }
            });
            appWindow.Closing([this](Microsoft::UI::Windowing::AppWindow const&,
                                     Microsoft::UI::Windowing::AppWindowClosingEventArgs const& args) {
                if (allowClose_ || !scheduleDirty_) return;
                args.Cancel(true);
                if (!navigationInProgress_)
                    ConfirmLeaveScheduleAsync(currentPage_, true);
            });
        }

        const auto theme = geodark::read_theme();
        ApplyWindowTheme(theme.apps == 0);
    }

    void MainWindow::ApplyWindowTheme(bool dark)
    {
        RootGrid().RequestedTheme(dark ? ElementTheme::Dark : ElementTheme::Light);
        if (auto appWindow = AppWindow(); appWindow && AppWindowTitleBar::IsCustomizationSupported())
        {
            auto titleBar = appWindow.TitleBar();
            titleBar.ButtonBackgroundColor(Colors::Transparent());
            titleBar.ButtonInactiveBackgroundColor(Colors::Transparent());
            if (dark)
            {
                titleBar.ButtonForegroundColor(MakeColor(255, 240, 240, 240));
                titleBar.ButtonHoverForegroundColor(Colors::White());
                titleBar.ButtonHoverBackgroundColor(MakeColor(24, 255, 255, 255));
                titleBar.ButtonPressedForegroundColor(MakeColor(255, 220, 220, 220));
                titleBar.ButtonPressedBackgroundColor(MakeColor(16, 255, 255, 255));
                titleBar.ButtonInactiveForegroundColor(MakeColor(255, 140, 140, 140));
            }
            else
            {
                titleBar.ButtonForegroundColor(MakeColor(255, 28, 28, 28));
                titleBar.ButtonHoverForegroundColor(Colors::Black());
                titleBar.ButtonHoverBackgroundColor(MakeColor(18, 0, 0, 0));
                titleBar.ButtonPressedForegroundColor(MakeColor(255, 64, 64, 64));
                titleBar.ButtonPressedBackgroundColor(MakeColor(12, 0, 0, 0));
                titleBar.ButtonInactiveForegroundColor(MakeColor(255, 130, 130, 130));
            }
        }
    }

    MainWindow::Page MainWindow::InitialPage() const
    {
        return startInGeneral_ ? Page::General : Page::Overview;
    }

    hstring MainWindow::PageTag(Page page) const
    {
        switch (page)
        {
        case Page::Appearance: return L"appearance";
        case Page::Schedule: return L"schedule";
        case Page::Diagnostics: return L"diagnostics";
        case Page::General: return L"general";
        default: return L"overview";
        }
    }

    MainWindow::Page MainWindow::PageFromTag(hstring const& tag) const
    {
        if (tag == L"appearance") return Page::Appearance;
        if (tag == L"schedule") return Page::Schedule;
        if (tag == L"diagnostics") return Page::Diagnostics;
        if (tag == L"general") return Page::General;
        return Page::Overview;
    }

    NavigationViewItem MainWindow::NavItemFor(Page page)
    {
        switch (page)
        {
        case Page::Appearance: return NavItemAppearance();
        case Page::Schedule: return NavItemSchedule();
        case Page::Diagnostics: return NavItemDiagnostics();
        case Page::General: return NavItemGeneral();
        default: return NavItemOverview();
        }
    }

    void MainWindow::SelectNavItem(Page page)
    {
        navigationGuard_ = true;
        NavView().SelectedItem(NavItemFor(page));
        navigationGuard_ = false;
    }

    void MainWindow::SwitchPage(Page page)
    {
        currentPage_ = page;
        OverviewView().Visibility(page == Page::Overview ? Visibility::Visible : Visibility::Collapsed);
        AppearanceView().Visibility(page == Page::Appearance ? Visibility::Visible : Visibility::Collapsed);
        ScheduleView().Visibility(page == Page::Schedule ? Visibility::Visible : Visibility::Collapsed);
        DiagnosticsView().Visibility(page == Page::Diagnostics ? Visibility::Visible : Visibility::Collapsed);
        GeneralView().Visibility(page == Page::General ? Visibility::Visible : Visibility::Collapsed);
        SelectNavItem(page);
        UpdatePollTimer();

        if (page == Page::Appearance)
        {
            LoadAppearanceFromConfig();
        }
        else if (page == Page::Schedule)
        {
            if (!scheduleDirty_) LoadScheduleFromConfig();
            RefreshSchedule();
        }
        else if (page == Page::General)
        {
            RefreshGeneral();
        }
        else
        {
            RefreshCurrentPage();
        }
    }

    void MainWindow::RequestNavigation(Page page)
    {
        if (page == currentPage_) return;
        if (currentPage_ == Page::Schedule && scheduleDirty_)
        {
            if (!navigationInProgress_) ConfirmLeaveScheduleAsync(page, false);
            return;
        }
        SwitchPage(page);
    }

    void MainWindow::UpdatePollTimer()
    {
        if (!pollTimer_) return;
        const bool livePage = currentPage_ == Page::Overview || currentPage_ == Page::Appearance ||
            currentPage_ == Page::Schedule || currentPage_ == Page::Diagnostics;
        if (livePage && !windowMinimized_)
        {
            if (!pollTimer_.IsRunning()) pollTimer_.Start();
        }
        else
        {
            pollTimer_.Stop();
        }
    }

    void MainWindow::RefreshCurrentPage()
    {
        RefreshSidebar();
        switch (currentPage_)
        {
        case Page::Appearance: RefreshAppearance(); break;
        case Page::Schedule: RefreshSchedule(); break;
        case Page::Diagnostics: RefreshDiagnostics(); break;
        case Page::General: RefreshGeneral(); break;
        default: RefreshOverview(); break;
        }
    }

    void MainWindow::RefreshSidebar()
    {
        const bool running = geodark::core_running();
        DaemonDot().Fill(running ? MakeBrush(255, 46, 204, 113) : MakeBrush(255, 231, 76, 60));
        DaemonStatusText().Text(running ? L"后台：运行中" : L"后台：未运行");
    }

    void MainWindow::RefreshOverview()
    {
        const auto config = geodark::load_config();
        const auto state = geodark::load_state();
        const auto theme = geodark::read_theme();
        if (theme.apps != lastThemeApps_ && (theme.apps == 0 || theme.apps == 1))
        {
            lastThemeApps_ = theme.apps;
            ApplyWindowTheme(theme.apps == 0);
        }

        std::vector<std::wstring> alerts;
        if (state.active_source == geodark::LocationSource::None)
        {
            OverviewPhaseText().Text(L"未知");
            OverviewSourceText().Text(L"等待可靠位置");
        }
        else
        {
            OverviewPhaseText().Text(state.polar
                ? (state.expected_light ? L"极昼" : L"极夜")
                : (state.expected_light ? L"白天" : L"夜晚"));
            OverviewSourceText().Text(geodark::location_source_name(state.active_source));
        }
        OverviewNextText().Text(state.next_switch_utc > 0
            ? geodark::format_local_time(state.next_switch_utc) : L"—");
        OverviewNextDetail().Text(geodark::has_automation(config)
            ? L"主题、桌面和锁屏共用的下一时段" : L"当前没有开启自动外观");

        if (state.active_source == geodark::LocationSource::None)
        {
            OverviewLocationText().Text(L"尚无位置");
            OverviewSolarDetail().Text(config.location_mode == geodark::LocationMode::Manual
                ? L"请填写有效的纬度与经度" : L"请授权 Windows 定位");
        }
        else
        {
            const double lat = config.location_mode == geodark::LocationMode::Manual
                ? config.manual_latitude : state.latitude;
            const double lon = config.location_mode == geodark::LocationMode::Manual
                ? config.manual_longitude : state.longitude;
            OverviewLocationText().Text(FormatFixed(lat, 4) + L", " + FormatFixed(lon, 4));
            OverviewSolarDetail().Text(L"日出 " + geodark::format_local_time(state.next_sunrise_utc) +
                L" · 日落 " + geodark::format_local_time(state.next_sunset_utc));
        }

        if (!config.auto_theme_enabled)
        {
            OverviewThemeState().Text(L"仅手动");
            OverviewThemeDetail().Text(L"当前应用/系统：" + FormatThemeLabel(theme.apps) + L" / " + FormatThemeLabel(theme.system));
        }
        else if (!state.theme_error.empty())
        {
            OverviewThemeState().Text(L"需要处理");
            OverviewThemeDetail().Text(state.theme_error);
            alerts.push_back(state.theme_error);
        }
        else if (state.override_active)
        {
            OverviewThemeState().Text(L"手动保护中");
            OverviewThemeDetail().Text(L"保持手动选择至 " +
                (state.override_until_utc > 0 ? geodark::format_local_time(state.override_until_utc) : L"下一交界"));
        }
        else
        {
            OverviewThemeState().Text(L"自动跟随");
            OverviewThemeDetail().Text(L"目标：" + std::wstring(state.expected_light ? L"浅色" : L"深色") +
                L" · 当前：" + FormatThemeLabel(theme.apps) + L" / " + FormatThemeLabel(theme.system));
        }

        if (!config.wallpaper_enabled)
        {
            OverviewWallpaperState().Text(L"已关闭");
            OverviewWallpaperDetail().Text(L"停止后续切换，保留当前图片。");
        }
        else if (!state.wallpaper.error.empty())
        {
            OverviewWallpaperState().Text(L"需要处理");
            OverviewWallpaperDetail().Text(state.wallpaper.error);
            alerts.push_back(state.wallpaper.error);
        }
        else
        {
            OverviewWallpaperState().Text(state.wallpaper.last_success_utc > 0 ? L"已应用" : L"已启用");
            OverviewWallpaperDetail().Text(state.wallpaper.last_success_utc > 0
                ? L"最近成功 " + geodark::format_local_time(state.wallpaper.last_success_utc)
                : L"等待当前昼夜与位置。");
        }

        if (!config.wallpaper_enabled)
        {
            OverviewLockState().Text(L"不可用");
            OverviewLockDetail().Text(L"先开启桌面背景，再选择是否同步。");
        }
        else if (!config.lockscreen_sync)
        {
            OverviewLockState().Text(L"未开启");
            OverviewLockDetail().Text(L"锁屏保持原来源。");
        }
        else if (!state.lockscreen.error.empty())
        {
            OverviewLockState().Text(L"需要处理");
            OverviewLockDetail().Text(state.lockscreen.error);
            alerts.push_back(state.lockscreen.error);
        }
        else
        {
            OverviewLockState().Text(state.lockscreen.last_success_utc > 0 ? L"已同步" : L"已启用");
            OverviewLockDetail().Text(state.lockscreen.last_success_utc > 0
                ? L"最近成功 " + geodark::format_local_time(state.lockscreen.last_success_utc)
                : L"等待当前昼夜与位置。");
        }

        if (geodark::has_automation(config) && state.active_source == geodark::LocationSource::None)
            alerts.insert(alerts.begin(), L"自动外观需要可靠位置；可在“昼夜计划”授权定位或填写坐标。");
        if (!alerts.empty())
        {
            OverviewAlertBar().Title(L"有事项需要处理");
            OverviewAlertBar().Message(hstring(alerts.front()));
            OverviewAlertBar().IsOpen(true);
        }
        else
        {
            OverviewAlertBar().IsOpen(false);
        }
    }

    void MainWindow::RefreshSelectedImages()
    {
        auto load = [](const std::wstring& path, Image const& image, TextBlock const& label) {
            if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
            {
                image.Source(nullptr);
                label.Text(path.empty() ? L"尚未选择" : L"受管图片已丢失，请重新选择");
                return;
            }
            std::wstring uri = L"file:///";
            for (const wchar_t ch : path) uri.push_back(ch == L'\\' ? L'/' : ch);
            BitmapImage bitmap;
            bitmap.UriSource(Uri(hstring(uri)));
            image.Source(bitmap);
            label.Text(SelectedImageName(path));
        };
        load(selectedDayPath_, ImgDayPreview(), LblDayImage());
        load(selectedNightPath_, ImgNightPreview(), LblNightImage());
    }

    void MainWindow::LoadAppearanceFromConfig()
    {
        const auto config = geodark::load_config();
        appearanceBase_ = config;
        selectedDayPath_ = config.wallpaper_day_path;
        selectedNightPath_ = config.wallpaper_night_path;
        loadingAppearance_ = true;
        CfgThemeAuto().IsOn(config.auto_theme_enabled);
        CfgWallpaperEnabled().IsOn(config.wallpaper_enabled);
        CfgLockScreenSync().IsOn(config.lockscreen_sync && config.wallpaper_enabled);
        loadingAppearance_ = false;
        RefreshSelectedImages();
        RefreshAppearance();
    }

    void MainWindow::RefreshAppearance()
    {
        const auto config = geodark::load_config();
        const auto state = geodark::load_state();
        const auto theme = geodark::read_theme();
        CfgLockScreenSync().IsEnabled(config.wallpaper_enabled);
        BtnRetryWallpaper().Visibility(config.wallpaper_enabled && !state.wallpaper.error.empty()
            ? Visibility::Visible : Visibility::Collapsed);
        BtnRetryLockScreen().Visibility(config.wallpaper_enabled && config.lockscreen_sync &&
            !state.lockscreen.error.empty() ? Visibility::Visible : Visibility::Collapsed);

        if (!config.auto_theme_enabled)
            LblThemeStatus().Text(L"自动跟随已关闭。可随时使用上方按钮手动切换。");
        else if (!state.theme_error.empty())
            LblThemeStatus().Text(state.theme_error);
        else if (state.override_active)
            LblThemeStatus().Text(L"你的手动主题正在受到保护，直到 " +
                (state.override_until_utc > 0 ? geodark::format_local_time(state.override_until_utc) : L"下一昼夜交界") + L"。");
        else
            LblThemeStatus().Text(L"自动跟随中 · 当前应用/系统：" + FormatThemeLabel(theme.apps) +
                L" / " + FormatThemeLabel(theme.system) + L" · 目标：" + (state.expected_light ? L"浅色" : L"深色"));

        if (!config.wallpaper_enabled)
            LblWallpaperStatus().Text(selectedDayPath_.empty() || selectedNightPath_.empty()
                ? L"可选择图片；选齐昼夜两张后再开启。"
                : L"已保存两张图片。开启后立即应用当前时段。关闭只停止后续切换。");
        else if (!state.wallpaper.error.empty())
            LblWallpaperStatus().Text(state.wallpaper.error);
        else if (state.wallpaper.last_success_utc > 0)
            LblWallpaperStatus().Text(L"最近成功应用：" + geodark::format_local_time(state.wallpaper.last_success_utc));
        else
            LblWallpaperStatus().Text(L"已开启，等待位置与当前昼夜目标。");

        if (!config.wallpaper_enabled || !config.lockscreen_sync)
            LblLockScreenStatus().Text(L"未开启。桌面背景继续独立工作，锁屏保持当前来源。");
        else if (!state.lockscreen.error.empty())
            LblLockScreenStatus().Text(state.lockscreen.error);
        else if (state.lockscreen.last_success_utc > 0)
            LblLockScreenStatus().Text(L"最近成功同步：" + geodark::format_local_time(state.lockscreen.last_success_utc));
        else
            LblLockScreenStatus().Text(L"已开启，等待应用当前昼夜图片。");
    }

    bool MainWindow::AppearanceOwnedFieldsEqual(const geodark::Config& left,
                                                const geodark::Config& right) const
    {
        return left.auto_theme_enabled == right.auto_theme_enabled &&
            left.wallpaper_enabled == right.wallpaper_enabled &&
            left.lockscreen_sync == right.lockscreen_sync &&
            left.wallpaper_generation == right.wallpaper_generation &&
            left.lockscreen_generation == right.lockscreen_generation &&
            left.wallpaper_day_path == right.wallpaper_day_path &&
            left.wallpaper_night_path == right.wallpaper_night_path;
    }

    bool MainWindow::CommitAppearance(bool retryWallpaper, bool retryLockscreen)
    {
        const bool themeEnabled = CfgThemeAuto().IsOn();
        const bool wallpaperEnabled = CfgWallpaperEnabled().IsOn();
        const bool lockscreenEnabled = wallpaperEnabled && CfgLockScreenSync().IsOn();
        if (wallpaperEnabled)
        {
            std::wstring error;
            if (selectedDayPath_.empty() || selectedNightPath_.empty())
            {
                ShowNotification(L"还缺一张图片", L"开启昼夜背景前，请分别选择白天和夜晚图片。", InfoBarSeverity::Warning);
                LoadAppearanceFromConfig();
                return false;
            }
            if (!geodark::validate_background_image(selectedDayPath_, nullptr, error) ||
                !geodark::validate_background_image(selectedNightPath_, nullptr, error))
            {
                ShowNotification(L"图片不可用", hstring(error), InfoBarSeverity::Warning);
                LoadAppearanceFromConfig();
                return false;
            }
        }

        const auto state = geodark::load_state();
        const bool currentLight = state.has_location ? state.expected_light : true;
        geodark::Config saved;
        const auto result = geodark::update_config_snapshot([&](geodark::Config& fresh) {
            if (!AppearanceOwnedFieldsEqual(fresh, appearanceBase_)) return geodark::ConfigMutation::Retry;
            const bool lockWasActive = fresh.wallpaper_enabled && fresh.lockscreen_sync;
            const bool currentChanged = wallpaperEnabled &&
                (!fresh.wallpaper_enabled ||
                 (currentLight ? fresh.wallpaper_day_path : fresh.wallpaper_night_path) !=
                 (currentLight ? selectedDayPath_ : selectedNightPath_));
            fresh.auto_theme_enabled = themeEnabled;
            fresh.wallpaper_enabled = wallpaperEnabled;
            fresh.lockscreen_sync = lockscreenEnabled;
            fresh.wallpaper_day_path = selectedDayPath_;
            fresh.wallpaper_night_path = selectedNightPath_;
            if (currentChanged || retryWallpaper) ++fresh.wallpaper_generation;
            if (lockscreenEnabled && (!lockWasActive || currentChanged || retryLockscreen))
                ++fresh.lockscreen_generation;
            return geodark::ConfigMutation::Apply;
        }, saved);

        if (result != geodark::ConfigUpdateResult::Ok)
        {
            ConfirmSavingFailure(result);
            LoadAppearanceFromConfig();
            return false;
        }

        appearanceBase_ = saved;
        selectedDayPath_ = saved.wallpaper_day_path;
        selectedNightPath_ = saved.wallpaper_night_path;
        loadingAppearance_ = true;
        CfgThemeAuto().IsOn(saved.auto_theme_enabled);
        CfgWallpaperEnabled().IsOn(saved.wallpaper_enabled);
        CfgLockScreenSync().IsOn(saved.lockscreen_sync);
        loadingAppearance_ = false;
        RefreshSelectedImages();
        RefreshAppearance();
        if (!geodark::launch_core())
            ShowNotification(L"后台未启动", L"设置已保存，但 GeoDark.exe 未能启动；可稍后在诊断页重试。", InfoBarSeverity::Warning);
        return true;
    }

    bool MainWindow::ScheduleOwnedFieldsEqual(const geodark::Config& left,
                                              const geodark::Config& right) const
    {
        return left.location_mode == right.location_mode &&
            left.has_manual_coordinates == right.has_manual_coordinates &&
            left.manual_latitude == right.manual_latitude &&
            left.manual_longitude == right.manual_longitude &&
            left.sunrise_offset_minutes == right.sunrise_offset_minutes &&
            left.sunset_offset_minutes == right.sunset_offset_minutes;
    }

    void MainWindow::LoadScheduleFromConfig()
    {
        const auto config = geodark::load_config();
        scheduleBase_ = config;
        loadingSchedule_ = true;
        CfgLocationMode().SelectedIndex(config.location_mode == geodark::LocationMode::Manual ? 1 : 0);
        CfgLatitude().Text(config.has_manual_coordinates ? hstring(FormatFixed(config.manual_latitude, 6)) : L"");
        CfgLongitude().Text(config.has_manual_coordinates ? hstring(FormatFixed(config.manual_longitude, 6)) : L"");
        CfgSunriseOffset().Value(static_cast<double>(config.sunrise_offset_minutes));
        CfgSunsetOffset().Value(static_cast<double>(config.sunset_offset_minutes));
        loadingSchedule_ = false;
        scheduleDirty_ = false;
        ScheduleDirtyBadge().Visibility(Visibility::Collapsed);
        BtnApplySchedule().IsEnabled(false);
        LblScheduleHint().Text(L"当前显示已保存的计划");
        UpdateCoordinateControls();
    }

    void MainWindow::UpdateCoordinateControls()
    {
        const bool manual = CfgLocationMode().SelectedIndex() == 1;
        CfgLatitude().IsEnabled(manual);
        CfgLongitude().IsEnabled(manual);
        BtnScheduleRefreshLoc().IsEnabled(!manual);
    }

    void MainWindow::MarkScheduleDirty()
    {
        scheduleDirty_ = true;
        ScheduleDirtyBadge().Visibility(Visibility::Visible);
        BtnApplySchedule().IsEnabled(true);
        LblScheduleHint().Text(L"修改尚未应用");
    }

    void MainWindow::ResetScheduleDraft()
    {
        LoadScheduleFromConfig();
        RefreshSchedule();
    }

    void MainWindow::RefreshSchedule()
    {
        const auto config = geodark::load_config();
        const auto state = geodark::load_state();
        SchedulePhaseText().Text(state.active_source == geodark::LocationSource::None
            ? L"未知" : (state.polar ? (state.expected_light ? L"极昼" : L"极夜")
                                      : (state.expected_light ? L"白天" : L"夜晚")));
        ScheduleSourceText().Text(geodark::location_source_name(state.active_source));
        ScheduleNextText().Text(state.next_switch_utc > 0
            ? geodark::format_local_time(state.next_switch_utc) : L"—");
        ScheduleSunText().Text(L"下次日出 " + geodark::format_local_time(state.next_sunrise_utc) +
            L" · 下次日落 " + geodark::format_local_time(state.next_sunset_utc));
        BtnApplySchedule().IsEnabled(scheduleDirty_);
        ScheduleDirtyBadge().Visibility(scheduleDirty_ ? Visibility::Visible : Visibility::Collapsed);
        LblScheduleHint().Text(scheduleDirty_ ? L"修改尚未应用" : L"当前显示已保存的计划");
        if (!scheduleDirty_) UpdateCoordinateControls();
        (void)config;
    }

    bool MainWindow::ApplySchedule()
    {
        const bool manual = CfgLocationMode().SelectedIndex() == 1;
        const std::wstring latitudeText = CfgLatitude().Text().c_str();
        const std::wstring longitudeText = CfgLongitude().Text().c_str();
        const bool anyCoordinates = !latitudeText.empty() || !longitudeText.empty();
        double latitude = 0.0, longitude = 0.0;
        bool hasCoordinates = false;
        if (manual && (latitudeText.empty() || longitudeText.empty()))
        {
            ShowNotification(L"计划无法应用", L"手动定位需要同时填写纬度和经度。", InfoBarSeverity::Warning);
            return false;
        }
        if (anyCoordinates)
        {
            if (!geodark::parse_coordinate(latitudeText, -90.0, 90.0, latitude) ||
                !geodark::parse_coordinate(longitudeText, -180.0, 180.0, longitude))
            {
                ShowNotification(L"计划无法应用", L"经纬度格式或范围无效（纬度 -90~90，经度 -180~180）。", InfoBarSeverity::Warning);
                return false;
            }
            hasCoordinates = true;
        }

        const double sunriseValue = CfgSunriseOffset().Value();
        const double sunsetValue = CfgSunsetOffset().Value();
        if (!std::isfinite(sunriseValue) || !std::isfinite(sunsetValue))
        {
            ShowNotification(L"计划无法应用", L"日出和日落偏移必须是 -120 到 +120 之间的整数。", InfoBarSeverity::Warning);
            return false;
        }
        const int sunrise = static_cast<int>(std::llround(sunriseValue));
        const int sunset = static_cast<int>(std::llround(sunsetValue));
        if (sunrise < -120 || sunrise > 120 || sunset < -120 || sunset > 120)
        {
            ShowNotification(L"计划无法应用", L"日出和日落偏移必须是 -120 到 +120 之间的整数。", InfoBarSeverity::Warning);
            return false;
        }

        geodark::Config saved;
        const auto result = geodark::update_config_snapshot([&](geodark::Config& fresh) {
            if (!ScheduleOwnedFieldsEqual(fresh, scheduleBase_)) return geodark::ConfigMutation::Retry;
            fresh.location_mode = manual ? geodark::LocationMode::Manual : geodark::LocationMode::Windows;
            fresh.has_manual_coordinates = hasCoordinates;
            if (hasCoordinates)
            {
                fresh.manual_latitude = latitude;
                fresh.manual_longitude = longitude;
            }
            fresh.sunrise_offset_minutes = sunrise;
            fresh.sunset_offset_minutes = sunset;
            return geodark::ConfigMutation::Apply;
        }, saved);
        if (result != geodark::ConfigUpdateResult::Ok)
        {
            ConfirmSavingFailure(result);
            ResetScheduleDraft();
            return false;
        }

        scheduleBase_ = saved;
        scheduleDirty_ = false;
        loadingSchedule_ = true;
        CfgLocationMode().SelectedIndex(saved.location_mode == geodark::LocationMode::Manual ? 1 : 0);
        CfgLatitude().Text(saved.has_manual_coordinates ? hstring(FormatFixed(saved.manual_latitude, 6)) : L"");
        CfgLongitude().Text(saved.has_manual_coordinates ? hstring(FormatFixed(saved.manual_longitude, 6)) : L"");
        CfgSunriseOffset().Value(static_cast<double>(saved.sunrise_offset_minutes));
        CfgSunsetOffset().Value(static_cast<double>(saved.sunset_offset_minutes));
        loadingSchedule_ = false;
        RefreshSchedule();
        if (!geodark::launch_core())
            ShowNotification(L"计划已保存", L"计划已保存，但后台未能启动。", InfoBarSeverity::Warning);
        else
        {
            if (saved.location_mode == geodark::LocationMode::Windows) geodark::signal_location_refresh();
            ShowNotification(L"计划已应用", L"主题、桌面背景与锁屏同步将使用新的共用昼夜计划。", InfoBarSeverity::Success);
        }
        return true;
    }

    bool MainWindow::ConfirmSavingFailure(geodark::ConfigUpdateResult result)
    {
        if (result == geodark::ConfigUpdateResult::Conflict)
        {
            ShowNotification(L"配置已变化", L"同一组设置在另一个窗口中被修改。已载入最新版本，没有覆盖对方的更改。", InfoBarSeverity::Warning);
            return false;
        }
        if (result == geodark::ConfigUpdateResult::Invalid)
        {
            ShowNotification(L"设置无效", L"输入未通过校验，没有写入任何配置。", InfoBarSeverity::Warning);
            return false;
        }
        ShowNotification(L"保存失败", L"无法写入当前用户配置，请检查注册表权限后重试。", InfoBarSeverity::Error);
        return false;
    }

    void MainWindow::RefreshDiagnostics()
    {
        const auto config = geodark::load_config();
        const auto state = geodark::load_state();
        const auto theme = geodark::read_theme();
        const bool running = geodark::core_running();
        DiagDaemonText().Text(running ? L"运行中 · 当前用户会话" : L"未运行");
        DiagLocationText().Text(geodark::location_source_name(state.active_source) +
            (state.location_error.empty() ? L"" : L" · " + state.location_error));
        DiagThemeText().Text(L"当前应用/系统：" + FormatThemeLabel(theme.apps) + L" / " + FormatThemeLabel(theme.system));
        DiagThemeError().Text(state.theme_error.empty()
            ? (config.auto_theme_enabled ? L"没有主题错误" : L"自动主题已关闭") : state.theme_error);
        DiagWallpaperText().Text(!config.wallpaper_enabled ? L"已关闭，保留当前图片。"
            : (!state.wallpaper.error.empty() ? state.wallpaper.error
                : (state.wallpaper.last_success_utc > 0
                    ? L"最近成功：" + geodark::format_local_time(state.wallpaper.last_success_utc)
                    : L"已开启，尚无成功记录。")));
        DiagLockText().Text(!config.lockscreen_sync ? L"未开启，锁屏保持原来源。"
            : (!state.lockscreen.error.empty() ? state.lockscreen.error
                : (state.lockscreen.last_success_utc > 0
                    ? L"最近成功：" + geodark::format_local_time(state.lockscreen.last_success_utc)
                    : L"已开启，尚无成功记录。")));
        BtnDiagRetryWallpaper().Visibility(config.wallpaper_enabled && !state.wallpaper.error.empty()
            ? Visibility::Visible : Visibility::Collapsed);
        BtnDiagRetryLock().Visibility(config.wallpaper_enabled && config.lockscreen_sync &&
            !state.lockscreen.error.empty() ? Visibility::Visible : Visibility::Collapsed);

        const std::wstring now = geodark::format_local_clock_hms();
        LogTimestampText().Text(L"仅当前页可见时刷新 · " + now);
        std::wstringstream log;
        log << L"[" << now << L"] [GeoDark] 当前诊断\n";
        log << L"后台: " << (running ? L"运行中" : L"未运行")
            << L" | 主题自动: " << (config.auto_theme_enabled ? L"开" : L"关")
            << L" | 背景: " << (config.wallpaper_enabled ? L"开" : L"关")
            << L" | 锁屏: " << (config.lockscreen_sync ? L"开" : L"关") << L"\n";
        log << L"位置: " << geodark::location_source_name(state.active_source);
        if (state.active_source != geodark::LocationSource::None)
            log << L" | 相位: " << (state.expected_light ? L"白天" : L"夜晚")
                << L" | 下一变化: " << geodark::format_local_time(state.next_switch_utc);
        log << L"\n";
        if (!state.location_error.empty()) log << L"定位: " << state.location_error << L"\n";
        if (!state.theme_error.empty()) log << L"主题: " << state.theme_error << L"\n";
        if (!state.wallpaper.error.empty()) log << L"桌面: " << state.wallpaper.error << L"\n";
        if (!state.lockscreen.error.empty()) log << L"锁屏: " << state.lockscreen.error << L"\n";
        log << L"执行程序只在切换背景或锁屏时短暂存在；空闲核心不因打开本页而增加轮询线程。";
        LogConsoleText().Text(log.str());
    }

    void MainWindow::RefreshGeneral()
    {
        const bool startup = geodark::startup_enabled();
        loadingGeneral_ = true;
        CfgStartupEnabled().IsOn(startup);
        loadingGeneral_ = false;
        GeneralServiceText().Text(geodark::core_running()
            ? L"后台状态：运行中。关闭控制中心不会停止后台。"
            : L"后台状态：未运行。登录后自动运行开启时会在下次登录启动。");
    }

    void MainWindow::ShowNotification(hstring const& title, hstring const& message, InfoBarSeverity severity)
    {
        NotificationBar().Title(title);
        NotificationBar().Message(message);
        NotificationBar().Severity(severity);
        NotificationBar().IsOpen(true);
        if (toastTimer_)
        {
            toastTimer_.Stop();
            toastTimer_.Start();
        }
    }

    void MainWindow::SwitchTheme(bool light)
    {
        const auto config = geodark::load_config();
        const auto state = geodark::load_state();
        if (config.auto_theme_enabled && HasReliableLocation(config, state))
        {
            geodark::OverrideCommand command{};
            command.sequence = geodark::next_override_sequence();
            command.lock = true;
            command.until_utc = state.next_switch_utc;
            if (!geodark::save_override_command(command) || !geodark::signal_manual_override())
                ShowNotification(L"提示", L"无法把手动主题选择传递给后台。", InfoBarSeverity::Warning);
        }
        if (!geodark::apply_theme(light))
        {
            ShowNotification(L"切换失败", L"无法写入或刷新 Windows 主题。", InfoBarSeverity::Error);
        }
        else
        {
            ApplyWindowTheme(!light);
            lastThemeApps_ = light ? 1 : 0;
            ShowNotification(L"主题已更新", light ? L"已切换为浅色" : L"已切换为深色", InfoBarSeverity::Success);
        }
        RefreshAppearance();
    }

    void MainWindow::RefreshLocation()
    {
        const auto config = geodark::load_config();
        if (config.location_mode == geodark::LocationMode::Manual)
        {
            ShowNotification(L"当前为手动坐标", L"请在“昼夜计划”中修改经纬度并应用。", InfoBarSeverity::Informational);
            return;
        }
        const bool wasRunning = geodark::core_running();
        if (!geodark::launch_core() || (wasRunning && !geodark::signal_location_refresh()))
            ShowNotification(L"定位刷新失败", L"后台未能接受定位请求，请确认 GeoDark.exe 位于同一目录。", InfoBarSeverity::Warning);
        else
            ShowNotification(L"已发送请求", L"已请求后台刷新位置。", InfoBarSeverity::Success);
        RefreshCurrentPage();
    }

    void MainWindow::LaunchAuthorizer()
    {
        const std::wstring path = geodark::core_executable_path();
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", path.c_str(),
            L"--authorize-location", nullptr, SW_SHOWNORMAL)) <= 32)
            ShowNotification(L"无法启动授权", L"请确认 GeoDark.exe 与界面位于同一目录。", InfoBarSeverity::Error);
    }

    void MainWindow::EnsureCore()
    {
        if (!geodark::launch_core())
            ShowNotification(L"后台未启动", L"设置已保存，但核心程序未能启动。可在诊断页检查安装目录。", InfoBarSeverity::Warning);
    }

    winrt::fire_and_forget MainWindow::PickBackgroundAsync(bool day)
    {
        try
        {
            Windows::Storage::Pickers::FileOpenPicker picker;
            picker.FileTypeFilter().Append(L".jpg");
            picker.FileTypeFilter().Append(L".jpeg");
            picker.FileTypeFilter().Append(L".png");
            picker.FileTypeFilter().Append(L".bmp");
            picker.as<::IInitializeWithWindow>()->Initialize(hwnd_);
            const Windows::Storage::StorageFile file = co_await picker.PickSingleFileAsync();
            if (!file) co_return;
            std::wstring managed, error;
            if (!geodark::import_background_image(file.Path().c_str(), managed, error))
            {
                ShowNotification(L"无法导入图片", hstring(error), InfoBarSeverity::Error);
                co_return;
            }
            if (day) selectedDayPath_ = managed;
            else selectedNightPath_ = managed;
            RefreshSelectedImages();
            if (CommitAppearance(false, false))
                ShowNotification(L"图片已保存", L"图片已复制到 GeoDark 数据目录；当前时段目标会按规则更新。", InfoBarSeverity::Success);
        }
        catch (const winrt::hresult_error& exception)
        {
            ShowNotification(L"无法选择图片", exception.message(), InfoBarSeverity::Error);
        }
        catch (...)
        {
            ShowNotification(L"无法选择图片", L"Windows 图片选择器未能完成操作。", InfoBarSeverity::Error);
        }
    }

    void MainWindow::OnNavSelectionChanged(NavigationView const&, NavigationViewSelectionChangedEventArgs const& args)
    {
        if (navigationGuard_) return;
        auto item = args.SelectedItemContainer();
        if (!item) return;
        auto tag = item.Tag().try_as<hstring>();
        if (!tag) return;
        const Page target = PageFromTag(*tag);
        if (target == currentPage_) return;
        if (currentPage_ == Page::Schedule && scheduleDirty_)
        {
            SelectNavItem(currentPage_);
            if (!navigationInProgress_) ConfirmLeaveScheduleAsync(target, false);
            return;
        }
        SwitchPage(target);
    }

    void MainWindow::OnOpenPageClick(IInspectable const& sender, RoutedEventArgs const&)
    {
        if (auto button = sender.try_as<FrameworkElement>())
        {
            if (auto tag = button.Tag().try_as<hstring>()) RequestNavigation(PageFromTag(*tag));
        }
    }

    void MainWindow::OnOpenPaletteClick(IInspectable const&, RoutedEventArgs const&)
    {
        ShowCommandPaletteAsync();
    }

    void MainWindow::OnCommandPaletteAccelerator(KeyboardAccelerator const&, KeyboardAcceleratorInvokedEventArgs const& args)
    {
        args.Handled(true);
        ShowCommandPaletteAsync();
    }

    void MainWindow::OnManualLightClick(IInspectable const&, RoutedEventArgs const&) { SwitchTheme(true); }
    void MainWindow::OnManualDarkClick(IInspectable const&, RoutedEventArgs const&) { SwitchTheme(false); }

    void MainWindow::OnRefreshStatusClick(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshCurrentPage();
        ShowNotification(L"已刷新", L"已重新读取当前诊断与后台状态。", InfoBarSeverity::Success);
    }

    void MainWindow::OnRefreshLocationClick(IInspectable const&, RoutedEventArgs const&) { RefreshLocation(); }
    void MainWindow::OnAuthorizeClick(IInspectable const&, RoutedEventArgs const&) { LaunchAuthorizer(); }

    void MainWindow::OnThemeAutoToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (loadingAppearance_) return;
        if (CommitAppearance(false, false))
            ShowNotification(L"主题开关已保存", CfgThemeAuto().IsOn() ? L"主题将随昼夜自动切换。" : L"主题保持手动，不再自动变化。",
                             InfoBarSeverity::Success);
    }

    void MainWindow::OnWallpaperEnabledToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (loadingAppearance_) return;
        if (!CfgWallpaperEnabled().IsOn())
        {
            loadingAppearance_ = true;
            CfgLockScreenSync().IsOn(false);
            loadingAppearance_ = false;
        }
        if (CommitAppearance(false, false))
            ShowNotification(L"桌面背景设置已保存", CfgWallpaperEnabled().IsOn()
                ? L"将按共用昼夜计划切换；当前时段会立即补齐。" : L"已停止后续切换，当前图片保留。",
                InfoBarSeverity::Success);
    }

    void MainWindow::OnLockScreenSyncToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (loadingAppearance_) return;
        if (!CfgWallpaperEnabled().IsOn())
        {
            loadingAppearance_ = true;
            CfgLockScreenSync().IsOn(false);
            loadingAppearance_ = false;
            return;
        }
        if (!CfgLockScreenSync().IsOn())
        {
            if (CommitAppearance(false, false))
                ShowNotification(L"锁屏同步已关闭", L"桌面背景继续切换，锁屏保留最后一张图片。", InfoBarSeverity::Success);
            return;
        }
        loadingAppearance_ = true;
        CfgLockScreenSync().IsOn(false);
        loadingAppearance_ = false;
        ConfirmLockScreenAsync();
    }

    winrt::fire_and_forget MainWindow::ConfirmLockScreenAsync()
    {
        ContentDialog dialog;
        dialog.XamlRoot(RootGrid().XamlRoot());
        dialog.Title(box_value(L"开启锁屏同步？"));
        dialog.Content(box_value(L"开启后会使用当前昼夜桌面图片。若锁屏原来使用 Windows 聚焦或幻灯片，这个来源会被替换；以后关闭同步无法自动恢复它，只会保留最后使用的图片。"));
        dialog.PrimaryButtonText(L"开启同步");
        dialog.CloseButtonText(L"取消");
        dialog.DefaultButton(ContentDialogButton::Close);
        const auto decision = co_await dialog.ShowAsync();
        if (decision == ContentDialogResult::Primary)
        {
            loadingAppearance_ = true;
            CfgLockScreenSync().IsOn(true);
            loadingAppearance_ = false;
            if (CommitAppearance(false, false))
                ShowNotification(L"锁屏同步已开启", L"已保存；当前昼夜图片会在后台确认后应用。", InfoBarSeverity::Success);
        }
    }

    void MainWindow::OnPickDayImageClick(IInspectable const&, RoutedEventArgs const&) { PickBackgroundAsync(true); }
    void MainWindow::OnPickNightImageClick(IInspectable const&, RoutedEventArgs const&) { PickBackgroundAsync(false); }

    void MainWindow::OnRetryWallpaperClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (currentPage_ != Page::Appearance) LoadAppearanceFromConfig();
        if (CommitAppearance(true, false))
            ShowNotification(L"已请求重试", L"已把桌面背景当前目标重新交给后台。", InfoBarSeverity::Success);
    }

    void MainWindow::OnRetryLockScreenClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (currentPage_ != Page::Appearance) LoadAppearanceFromConfig();
        if (!CfgWallpaperEnabled().IsOn() || !CfgLockScreenSync().IsOn())
        {
            ShowNotification(L"无法重试", L"请先在“外观”中开启桌面背景和锁屏同步。", InfoBarSeverity::Warning);
            return;
        }
        if (CommitAppearance(false, true))
            ShowNotification(L"已请求重试", L"已把锁屏当前目标重新交给后台。", InfoBarSeverity::Success);
    }

    void MainWindow::OnLocationModeChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (loadingSchedule_) return;
        UpdateCoordinateControls();
        MarkScheduleDirty();
    }

    void MainWindow::OnCoordinateTextChanged(IInspectable const&, TextChangedEventArgs const&)
    {
        if (!loadingSchedule_) MarkScheduleDirty();
    }

    void MainWindow::OnOffsetValueChanged(IInspectable const&, NumberBoxValueChangedEventArgs const&)
    {
        if (!loadingSchedule_) MarkScheduleDirty();
    }

    void MainWindow::OnApplyScheduleClick(IInspectable const&, RoutedEventArgs const&)
    {
        ApplySchedule();
    }

    void MainWindow::OnStartupToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (loadingGeneral_) return;
        const bool requested = CfgStartupEnabled().IsOn();
        if (!geodark::set_startup_enabled(requested))
        {
            loadingGeneral_ = true;
            CfgStartupEnabled().IsOn(!requested);
            loadingGeneral_ = false;
            ShowNotification(L"保存失败", L"无法更新当前用户的开机启动项。", InfoBarSeverity::Error);
            return;
        }
        ShowNotification(L"启动偏好已保存", requested ? L"下次登录 Windows 后将自动启动后台。" : L"已关闭登录后自动启动。",
                         InfoBarSeverity::Success);
    }

    void MainWindow::OnOpenRepositoryClick(IInspectable const& sender, RoutedEventArgs const&)
    {
        if (auto element = sender.try_as<FrameworkElement>())
        {
            if (auto tag = element.Tag().try_as<hstring>(); tag && *tag == L"github")
                OpenRepositoryAsync(false);
            else
                OpenRepositoryAsync(true);
        }
    }

    winrt::fire_and_forget MainWindow::OpenRepositoryAsync(bool codeberg)
    {
        const std::wstring service = codeberg ? L"Codeberg" : L"GitHub";
        const std::wstring url = codeberg ? codeberg_repository_url : github_repository_url;
        try
        {
            const bool launched = co_await Launcher::LaunchUriAsync(Uri(hstring(url)));
            if (!launched)
                ShowNotification(hstring(L"无法打开 " + service), L"Windows 没有启动默认浏览器，请稍后重试。", InfoBarSeverity::Warning);
        }
        catch (const winrt::hresult_error& exception)
        {
            ShowNotification(hstring(L"无法打开 " + service), exception.message(), InfoBarSeverity::Error);
        }
        catch (...)
        {
            ShowNotification(hstring(L"无法打开 " + service), L"默认浏览器未能打开项目仓库。", InfoBarSeverity::Error);
        }
    }

    winrt::fire_and_forget MainWindow::ConfirmLeaveScheduleAsync(Page target, bool closeAfter)
    {
        navigationInProgress_ = true;
        ContentDialog dialog;
        dialog.XamlRoot(RootGrid().XamlRoot());
        dialog.Title(box_value(L"昼夜计划还有未应用的修改"));
        dialog.Content(box_value(closeAfter
            ? L"可以应用后关闭、放弃修改后关闭，或留在此页继续编辑。"
            : L"可以应用后离开、放弃修改后离开，或留在此页继续编辑。"));
        dialog.PrimaryButtonText(closeAfter ? L"应用并关闭" : L"应用并离开");
        dialog.SecondaryButtonText(closeAfter ? L"放弃并关闭" : L"放弃修改");
        dialog.CloseButtonText(L"留在此页");
        dialog.DefaultButton(ContentDialogButton::Primary);
        const auto decision = co_await dialog.ShowAsync();
        bool proceed = false;
        if (decision == ContentDialogResult::Primary)
        {
            proceed = ApplySchedule();
        }
        else if (decision == ContentDialogResult::Secondary)
        {
            ResetScheduleDraft();
            proceed = true;
        }
        if (!proceed)
        {
            SelectNavItem(Page::Schedule);
            navigationInProgress_ = false;
            co_return;
        }
        navigationInProgress_ = false;
        if (closeAfter)
        {
            allowClose_ = true;
            Close();
        }
        else
        {
            SwitchPage(target);
        }
    }

    winrt::fire_and_forget MainWindow::ShowCommandPaletteAsync()
    {
        if (paletteOpen_) co_return;
        paletteOpen_ = true;
        struct PaletteCommand
        {
            std::wstring label;
            std::wstring hint;
            std::wstring group;
            std::function<void()> run;
        };
        std::vector<PaletteCommand> commands = {
            { L"前往概览", L"当前昼夜与外观状态", L"页面", [this]() { RequestNavigation(Page::Overview); } },
            { L"前往外观", L"主题、背景图片与锁屏同步", L"页面", [this]() { RequestNavigation(Page::Appearance); } },
            { L"前往昼夜计划", L"定位、坐标与日照偏移", L"页面", [this]() { RequestNavigation(Page::Schedule); } },
            { L"前往诊断", L"错误、后台与实时控制台", L"页面", [this]() { RequestNavigation(Page::Diagnostics); } },
            { L"打开常规与关于", L"登录启动与版本信息", L"页面", [this]() { RequestNavigation(Page::General); } },
            { L"立即刷新", L"重新读取当前页面状态", L"操作", [this]() { RefreshCurrentPage(); } },
            { L"刷新定位", L"请求后台重新定位", L"操作", [this]() { RefreshLocation(); } },
            { L"打开定位授权", L"Windows 位置权限", L"操作", [this]() { LaunchAuthorizer(); } },
            { L"切换为浅色主题", L"立即生效并保护当前时段", L"外观", [this]() { SwitchTheme(true); } },
            { L"切换为深色主题", L"立即生效并保护当前时段", L"外观", [this]() { SwitchTheme(false); } },
        };

        ContentDialog dialog;
        dialog.XamlRoot(RootGrid().XamlRoot());
        dialog.Title(box_value(L"命令面板"));
        dialog.CloseButtonText(L"关闭");
        dialog.DefaultButton(ContentDialogButton::None);
        StackPanel panel;
        panel.Spacing(10);
        panel.MinWidth(420);
        TextBox searchBox;
        searchBox.PlaceholderText(L"输入页面、操作或主题关键字…");
        ListView listView;
        listView.MaxHeight(310);
        listView.SelectionMode(ListViewSelectionMode::Single);
        listView.IsItemClickEnabled(true);
        std::vector<size_t> visible;
        auto populate = [&](const std::wstring& query) {
            listView.Items().Clear();
            visible.clear();
            const std::wstring needle = ToLowerW(query);
            for (size_t index = 0; index < commands.size(); ++index)
            {
                const auto haystack = ToLowerW(commands[index].label + L" " + commands[index].hint + L" " + commands[index].group);
                if (!needle.empty() && haystack.find(needle) == std::wstring::npos) continue;
                visible.push_back(index);
                StackPanel contents;
                contents.Spacing(2);
                TextBlock label;
                label.Text(commands[index].label);
                label.FontWeight(Microsoft::UI::Text::FontWeights::SemiBold());
                TextBlock hint;
                hint.Text(commands[index].group + L" · " + commands[index].hint);
                hint.FontSize(12);
                hint.Opacity(0.7);
                contents.Children().Append(label);
                contents.Children().Append(hint);
                listView.Items().Append(contents);
            }
            if (!visible.empty()) listView.SelectedIndex(0);
        };
        populate(L"");
        std::function<void()> pending;
        auto execute = [&](int index) {
            if (index >= 0 && static_cast<size_t>(index) < visible.size())
            {
                pending = commands[visible[static_cast<size_t>(index)]].run;
                dialog.Hide();
            }
        };
        searchBox.TextChanged([&](auto&&, auto&&) { populate(searchBox.Text().c_str()); });
        searchBox.KeyDown([&](IInspectable const&, KeyRoutedEventArgs const& args) {
            if (visible.empty()) return;
            const int count = static_cast<int>(visible.size());
            const int current = listView.SelectedIndex();
            if (args.Key() == VirtualKey::Down) { listView.SelectedIndex((current + 1) % count); args.Handled(true); }
            else if (args.Key() == VirtualKey::Up) { listView.SelectedIndex((current - 1 + count) % count); args.Handled(true); }
            else if (args.Key() == VirtualKey::Enter) { execute(current >= 0 ? current : 0); args.Handled(true); }
        });
        listView.ItemClick([&](IInspectable const&, ItemClickEventArgs const& args) {
            uint32_t index = 0;
            if (listView.Items().IndexOf(args.ClickedItem(), index)) execute(static_cast<int>(index));
        });
        panel.Children().Append(searchBox);
        panel.Children().Append(listView);
        dialog.Content(panel);
        dialog.Opened([searchBox](auto&&, auto&&) { searchBox.Focus(FocusState::Programmatic); });
        co_await dialog.ShowAsync();
        paletteOpen_ = false;
        if (pending) pending();
    }
}
