#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "settings.h"

using namespace winrt;
using namespace Microsoft::UI;
using namespace Microsoft::UI::Dispatching;
using namespace Microsoft::UI::Windowing;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Media;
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
            std::wstringstream ss;
            ss << std::fixed << std::setprecision(precision) << value;
            return ss.str();
        }

        std::wstring FormatThemeLabel(int value)
        {
            if (value == 1) return L"浅色";
            if (value == 0) return L"深色";
            return L"未知";
        }

        std::wstring ToLowerW(std::wstring text)
        {
            for (auto& ch : text)
            {
                ch = static_cast<wchar_t>(towlower(ch));
            }
            return text;
        }
    }

    MainWindow::MainWindow() : MainWindow(false) {}

    MainWindow::MainWindow(bool startInSettings) : startInSettings_(startInSettings)
    {
        InitializeComponent();
        ConfigureWindow();

        // 3-second polling timer (pauses automatically when window is minimized).
        pollTimer_ = DispatcherQueue().CreateTimer();
        pollTimer_.Interval(std::chrono::seconds(3));
        pollTimer_.Tick([this](auto&&, auto&&) {
            RefreshAll(false);
        });

        // 3.5-second notification auto-dismiss timer.
        toastTimer_ = DispatcherQueue().CreateTimer();
        toastTimer_.Interval(std::chrono::milliseconds(3500));
        toastTimer_.IsRepeating(false);
        toastTimer_.Tick([this](auto&&, auto&&) {
            NotificationBar().IsOpen(false);
        });

        SwitchView(startInSettings_);
        RefreshAll(true);
        pollTimer_.Start();

        Closed([this](auto&&, auto&&) {
            if (pollTimer_) pollTimer_.Stop();
            if (toastTimer_) toastTimer_.Stop();
        });
    }

    void MainWindow::ConfigureWindow()
    {
        Title(L"GeoDark");

        auto windowNative = this->try_as<::IWindowNative>();
        if (windowNative)
        {
            windowNative->get_WindowHandle(&hwnd_);
        }

        ExtendsContentIntoTitleBar(true);
        SetTitleBar(AppTitleBar());

        // Reuse the project's existing icon.png in the top-left title bar.
        const std::wstring pngPath = geodark::module_directory() + L"\\icon.png";
        if (GetFileAttributesW(pngPath.c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            std::wstring uriPath = pngPath;
            std::replace(uriPath.begin(), uriPath.end(), L'\\', L'/');
            Microsoft::UI::Xaml::Media::Imaging::BitmapImage bmp(Uri(L"file:///" + uriPath));
            TitleBarIcon().Source(bmp);
        }

        if (auto appWindow = AppWindow())
        {
            // Apply application icon from executable directory or embedded resource.
            const std::wstring iconPath = geodark::module_directory() + L"\\geodark.ico";
            if (GetFileAttributesW(iconPath.c_str()) != INVALID_FILE_ATTRIBUTES)
            {
                appWindow.SetIcon(iconPath);
            }
            else if (hwnd_)
            {
                HICON icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
                if (icon)
                {
                    appWindow.SetIcon(GetIconIdFromIcon(icon));
                }
            }

            // DPI-aware initial sizing & centering.
            UINT dpi = hwnd_ ? GetDpiForWindow(hwnd_) : 96;
            if (dpi == 0) dpi = 96;
            const int width = MulDiv(980, dpi, 96);
            const int height = MulDiv(680, dpi, 96);
            appWindow.Resize(SizeInt32{ width, height });

            if (auto displayArea = DisplayArea::GetFromWindowId(appWindow.Id(), DisplayAreaFallback::Primary))
            {
                const auto workArea = displayArea.WorkArea();
                const int x = workArea.X + (workArea.Width - width) / 2;
                const int y = workArea.Y + (workArea.Height - height) / 2;
                appWindow.Move(PointInt32{ x, y });
            }

            // Pause polling while minimized; resume and refresh immediately on restore.
            appWindow.Changed([this](Microsoft::UI::Windowing::AppWindow const& sender, AppWindowChangedEventArgs const& args) {
                if (!args.DidPresenterChange() || !pollTimer_) return;
                if (auto presenter = sender.Presenter().try_as<OverlappedPresenter>())
                {
                    if (presenter.State() == OverlappedPresenterState::Minimized)
                    {
                        pollTimer_.Stop();
                    }
                    else
                    {
                        RefreshAll(false);
                        if (!pollTimer_.IsRunning()) pollTimer_.Start();
                    }
                }
            });
        }

        const auto theme = geodark::read_theme();
        ApplyWindowTheme(theme.apps == 0);
    }

    void MainWindow::ApplyWindowTheme(bool dark)
    {
        RootGrid().RequestedTheme(dark ? ElementTheme::Dark : ElementTheme::Light);

        if (auto appWindow = AppWindow())
        {
            if (AppWindowTitleBar::IsCustomizationSupported())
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
    }

    void MainWindow::SwitchView(bool toSettings)
    {
        if (toSettings)
        {
            NavView().SelectedItem(NavItemSettings());
            StatusView().Visibility(Visibility::Collapsed);
            SettingsView().Visibility(Visibility::Visible);
        }
        else
        {
            NavView().SelectedItem(NavItemStatus());
            SettingsView().Visibility(Visibility::Collapsed);
            StatusView().Visibility(Visibility::Visible);
        }
    }

    void MainWindow::RefreshAll(bool forceSyncSettings)
    {
        const geodark::Config config = geodark::load_config();
        const geodark::State state = geodark::load_state();
        const geodark::ThemeValues theme = geodark::read_theme();
        const bool startup = geodark::startup_enabled();
        const bool running = geodark::core_running();

        if (theme.apps != lastThemeApps_ && (theme.apps == 0 || theme.apps == 1))
        {
            lastThemeApps_ = theme.apps;
            ApplyWindowTheme(theme.apps == 0);
        }

        const auto okBrush = MakeBrush(255, 46, 204, 113);
        const auto warnBrush = MakeBrush(255, 243, 156, 18);
        const auto errBrush = MakeBrush(255, 231, 76, 60);

        // Sidebar daemon status pill.
        DaemonDot().Fill(running ? okBrush : errBrush);
        DaemonStatusText().Text(running ? L"后台：运行中" : L"后台：未运行");

        // Sidebar environment summary.
        if (config.location_mode == geodark::LocationMode::Manual)
        {
            EnvValLocation().Text(L"手动坐标");
            EnvDotLocation().Fill(config.has_manual_coordinates ? okBrush : warnBrush);
        }
        else
        {
            EnvValLocation().Text(state.has_location ? L"已取得" : L"未取得");
            EnvDotLocation().Fill(state.has_location ? okBrush : warnBrush);
        }

        if (state.active_source == geodark::LocationSource::None)
        {
            EnvValSolar().Text(L"未知");
            EnvDotSolar().Fill(warnBrush);
        }
        else
        {
            EnvValSolar().Text(state.expected_light ? L"白天" : L"夜晚");
            EnvDotSolar().Fill(state.polar ? warnBrush : okBrush);
        }

        const std::wstring appThemeStr = FormatThemeLabel(theme.apps);
        const std::wstring sysThemeStr = FormatThemeLabel(theme.system);
        EnvValTheme().Text(appThemeStr + L" / " + sysThemeStr);
        EnvDotTheme().Fill(okBrush);

        // Status Card 1: Solar Phase.
        if (state.active_source == geodark::LocationSource::None)
        {
            SolarTagText().Text(L"未知");
            SolarCardIcon().Glyph(L"\uE706");
        }
        else if (state.expected_light)
        {
            SolarTagText().Text(state.polar ? L"白天 (极昼)" : L"白天");
            SolarCardIcon().Glyph(L"\uE706");
        }
        else
        {
            SolarTagText().Text(state.polar ? L"夜晚 (极夜)" : L"夜晚");
            SolarCardIcon().Glyph(L"\uE708");
        }
        ValNextSunrise().Text(geodark::format_local_time(state.next_sunrise_utc));
        ValNextSunset().Text(geodark::format_local_time(state.next_sunset_utc));
        LblNextSwitch().Text(config.auto_enabled ? L"下次切换" : L"下次太阳变化");
        ValNextSwitch().Text(geodark::format_local_time(state.next_switch_utc));

        // Status Card 2: Geolocation.
        const bool hasCoords = (config.location_mode == geodark::LocationMode::Manual)
            ? config.has_manual_coordinates
            : state.has_location;
        LocationTagText().Text(hasCoords ? L"已就绪" : L"等待定位");
        ValSource().Text(geodark::location_source_name(state.active_source));
        if (state.active_source != geodark::LocationSource::None)
        {
            const double lat = config.location_mode == geodark::LocationMode::Manual
                ? config.manual_latitude : state.latitude;
            const double lon = config.location_mode == geodark::LocationMode::Manual
                ? config.manual_longitude : state.longitude;
            ValCoords().Text(FormatFixed(lat, 4) + L", " + FormatFixed(lon, 4));
        }
        else
        {
            ValCoords().Text(L"--");
        }

        if (config.location_mode == geodark::LocationMode::Windows)
        {
            std::wstring locTime = geodark::format_local_time(state.location_utc);
            if (state.has_location && state.accuracy_meters > 0.0)
            {
                locTime += L" (约 " + std::to_wstring(static_cast<long long>(std::llround(state.accuracy_meters))) + L" 米)";
            }
            ValLastLoc().Text(locTime);
        }
        else
        {
            ValLastLoc().Text(L"手动输入");
        }

        // Status Card 3: Windows Theme.
        ThemeTagText().Text(appThemeStr);
        ValThemeApps().Text(appThemeStr);
        ValThemeSystem().Text(sysThemeStr);
        if (state.override_active)
        {
            const std::wstring until = state.override_until_utc > 0
                ? geodark::format_local_time(state.override_until_utc)
                : L"下一次太阳事件";
            ValOverride().Text(L"覆盖至 " + until);
        }
        else
        {
            ValOverride().Text(L"未激活");
        }

        // Live Diagnostic Console.
        const std::wstring nowClock = geodark::format_local_clock_hms();
        LogTimestampText().Text(L"轮询周期：3 秒  ·  上次更新 " + nowClock);

        std::wstringstream log;
        log << L"[" << nowClock << L"] [GeoDark] 运行参数检查\n";
        log << L"[" << nowClock << L"] 后台进程: " << (running ? L"运行中 (已就绪)" : L"未运行") << L"\n";
        log << L"[" << nowClock << L"] 自动模式: " << (config.auto_enabled ? L"开启" : L"关闭")
            << L" | 定位模式: "
            << (config.location_mode == geodark::LocationMode::Manual ? L"手动坐标" : L"Windows 自动定位") << L"\n";
        log << L"[" << nowClock << L"] 位置来源: " << geodark::location_source_name(state.active_source) << L"\n";
        if (state.active_source != geodark::LocationSource::None)
        {
            const double lat = config.location_mode == geodark::LocationMode::Manual
                ? config.manual_latitude : state.latitude;
            const double lon = config.location_mode == geodark::LocationMode::Manual
                ? config.manual_longitude : state.longitude;
            log << L"[" << nowClock << L"] 当前经纬度: 纬度 " << FormatFixed(lat, 6)
                << L", 经度 " << FormatFixed(lon, 6) << L"\n";
        }
        log << L"[" << nowClock << L"] 下次日出: " << geodark::format_local_time(state.next_sunrise_utc)
            << L" | 下次日落: " << geodark::format_local_time(state.next_sunset_utc) << L"\n";
        log << L"[" << nowClock << L"] 下次切换目标: " << geodark::format_local_time(state.next_switch_utc) << L"\n";
        log << L"[" << nowClock << L"] Windows 主题: 应用 " << appThemeStr << L" / 系统 " << sysThemeStr;
        if (state.override_active)
        {
            const std::wstring until = state.override_until_utc > 0
                ? geodark::format_local_time(state.override_until_utc)
                : L"下一次太阳事件";
            log << L"\n[" << nowClock << L"] 手动临时覆盖: 生效至 " << until;
        }
        if (!state.location_error.empty())
        {
            log << L"\n[" << nowClock << L"] 定位诊断信息: " << state.location_error;
        }
        if (!state.theme_error.empty())
        {
            log << L"\n[" << nowClock << L"] 主题设置错误: " << state.theme_error;
        }
        LogConsoleText().Text(log.str());

        // Sync Settings form only when requested or untouched by the user.
        if (forceSyncSettings || !settingsDirty_)
        {
            loadingSettings_ = true;
            CfgAutoEnabled().IsOn(config.auto_enabled);
            CfgStartupEnabled().IsOn(startup);
            CfgLocationMode().SelectedIndex(config.location_mode == geodark::LocationMode::Manual ? 1 : 0);
            if (config.has_manual_coordinates)
            {
                CfgLatitude().Text(FormatFixed(config.manual_latitude, 6));
                CfgLongitude().Text(FormatFixed(config.manual_longitude, 6));
            }
            else if (forceSyncSettings)
            {
                CfgLatitude().Text(L"");
                CfgLongitude().Text(L"");
            }
            CfgSunriseOffset().Value(static_cast<double>(config.sunrise_offset_minutes));
            CfgSunsetOffset().Value(static_cast<double>(config.sunset_offset_minutes));
            loadingSettings_ = false;
            UpdateCoordinateControls();
        }
    }

    void MainWindow::UpdateCoordinateControls()
    {
        const bool isManual = CfgLocationMode().SelectedIndex() == 1;
        CfgLatitude().IsEnabled(isManual);
        CfgLongitude().IsEnabled(isManual);
        BtnQuickRefreshLoc().IsEnabled(!isManual && CfgAutoEnabled().IsOn());
    }

    void MainWindow::SwitchTheme(bool light)
    {
        const geodark::Config config = geodark::load_config();
        const geodark::State state = geodark::load_state();
        if (config.auto_enabled)
        {
            const bool available = config.location_mode == geodark::LocationMode::Manual
                ? config.has_manual_coordinates : state.has_location;
            if (available)
            {
                geodark::OverrideCommand command{};
                command.sequence = geodark::next_override_sequence();
                command.lock = true;
                command.until_utc = state.next_switch_utc;
                if (!geodark::save_override_command(command) || !geodark::signal_manual_override())
                {
                    ShowNotification(L"提示", L"无法传递手动覆盖指令到后台进程。", InfoBarSeverity::Warning);
                }
            }
        }

        if (!geodark::apply_theme(light))
        {
            ShowNotification(L"切换失败", L"无法写入或刷新 Windows 主题。", InfoBarSeverity::Error);
        }
        else
        {
            ApplyWindowTheme(!light);
            lastThemeApps_ = light ? 1 : 0;
            ShowNotification(L"主题已更新", light ? L"已切换为浅色主题" : L"已切换为深色主题", InfoBarSeverity::Success);
        }
        RefreshAll(false);
    }

    void MainWindow::RefreshLocation()
    {
        const bool wasRunning = geodark::core_running();
        if (!geodark::launch_core() || (wasRunning && !geodark::signal_location_refresh()))
        {
            ShowNotification(L"定位刷新失败", L"后台未能接受定位请求，请确认 GeoDark.exe 位于同一目录。", InfoBarSeverity::Warning);
        }
        else
        {
            ShowNotification(L"已发送请求", L"已请求后台刷新定位", InfoBarSeverity::Success);
        }
        RefreshAll(false);
    }

    void MainWindow::LaunchAuthorizer()
    {
        const std::wstring path = geodark::core_executable_path();
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd_, L"open", path.c_str(),
                                                    L"--authorize-location", nullptr,
                                                    SW_SHOWNORMAL)) <= 32)
        {
            ShowNotification(L"无法启动授权", L"无法启动定位授权窗口，请确认 GeoDark.exe 存在。", InfoBarSeverity::Error);
        }
    }

    void MainWindow::SaveSettings()
    {
        geodark::Config config = geodark::load_config();
        config.auto_enabled = CfgAutoEnabled().IsOn();
        config.location_mode = CfgLocationMode().SelectedIndex() == 1
            ? geodark::LocationMode::Manual : geodark::LocationMode::Windows;

        const std::wstring latText = CfgLatitude().Text().c_str();
        const std::wstring lonText = CfgLongitude().Text().c_str();
        const bool hasText = !latText.empty() && !lonText.empty();

        if (config.location_mode == geodark::LocationMode::Manual && !hasText)
        {
            ShowNotification(L"参数校验失败", L"手动定位需要输入经纬度。", InfoBarSeverity::Warning);
            return;
        }

        if (hasText)
        {
            if (!geodark::parse_coordinate(latText, -90.0, 90.0, config.manual_latitude) ||
                !geodark::parse_coordinate(lonText, -180.0, 180.0, config.manual_longitude))
            {
                ShowNotification(L"参数校验失败", L"经纬度格式或范围无效（纬度 -90~90，经度 -180~180）。", InfoBarSeverity::Warning);
                return;
            }
            config.has_manual_coordinates = true;
        }
        else
        {
            config.has_manual_coordinates = false;
        }

        const double rawSunrise = CfgSunriseOffset().Value();
        const double rawSunset = CfgSunsetOffset().Value();
        if (!std::isfinite(rawSunrise) || !std::isfinite(rawSunset))
        {
            ShowNotification(L"参数校验失败", L"偏移必须是 -120 到 +120 之间的整数。", InfoBarSeverity::Warning);
            return;
        }
        const int sunriseOffset = static_cast<int>(std::llround(rawSunrise));
        const int sunsetOffset = static_cast<int>(std::llround(rawSunset));
        if (sunriseOffset < -120 || sunriseOffset > 120 || sunsetOffset < -120 || sunsetOffset > 120)
        {
            ShowNotification(L"参数校验失败", L"偏移必须是 -120 到 +120 之间的整数。", InfoBarSeverity::Warning);
            return;
        }
        config.sunrise_offset_minutes = sunriseOffset;
        config.sunset_offset_minutes = sunsetOffset;

        const bool startup = CfgStartupEnabled().IsOn();
        if (!geodark::save_config(config) || !geodark::set_startup_enabled(startup))
        {
            ShowNotification(L"保存失败", L"保存设置失败，请检查当前用户注册表权限。", InfoBarSeverity::Error);
            return;
        }

        settingsDirty_ = false;

        if (!geodark::launch_core())
        {
            ShowNotification(L"后台启动失败", L"设置已保存，但后台程序启动失败。请确认 GeoDark.exe 位于同一目录。", InfoBarSeverity::Warning);
        }
        else
        {
            geodark::signal_location_refresh();
            ShowNotification(L"保存成功", L"设置已成功保存并同步到后台服务。", InfoBarSeverity::Success);
        }

        if (config.auto_enabled && config.location_mode == geodark::LocationMode::Windows &&
            !geodark::load_state().has_location)
        {
            LaunchAuthorizer();
        }

        RefreshAll(true);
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

    winrt::fire_and_forget MainWindow::ShowCommandPaletteAsync()
    {
        if (paletteOpen_) co_return;
        paletteOpen_ = true;

        struct PaletteCmd
        {
            std::wstring label;
            std::wstring hint;
            std::wstring group;
            std::function<void()> run;
        };

        std::vector<PaletteCmd> commands = {
            { L"前往运行状态", L"运行概览与诊断控制台", L"视图", [this]() { SwitchView(false); } },
            { L"前往参数设置", L"打开偏好设置", L"视图", [this]() { SwitchView(true); } },
            { L"立即刷新状态", L"重新读取后台与定位", L"操作", [this]() { RefreshAll(false); } },
            { L"刷新定位", L"请求后台重新定位", L"操作", [this]() { RefreshLocation(); } },
            { L"打开定位授权", L"Windows 位置权限", L"操作", [this]() { LaunchAuthorizer(); } },
            { L"保存当前设置", L"写入参数并同步后台", L"操作", [this]() { SaveSettings(); } },
            { L"切换为浅色主题", L"立即生效", L"主题", [this]() { SwitchTheme(true); } },
            { L"切换为深色主题", L"立即生效", L"主题", [this]() { SwitchTheme(false); } },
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
        searchBox.PlaceholderText(L"输入关键字筛选视图、操作或主题命令...");

        ListView listView;
        listView.MaxHeight(300);
        listView.SelectionMode(ListViewSelectionMode::Single);
        listView.IsItemClickEnabled(true);

        std::vector<size_t> visibleIndices;
        auto populate = [&](std::wstring const& query) {
            listView.Items().Clear();
            visibleIndices.clear();
            const std::wstring q = ToLowerW(query);
            for (size_t i = 0; i < commands.size(); ++i)
            {
                const std::wstring hay = ToLowerW(commands[i].label + L" " + commands[i].hint + L" " + commands[i].group);
                if (!q.empty() && hay.find(q) == std::wstring::npos) continue;
                visibleIndices.push_back(i);

                Grid row;
                row.Padding(Thickness{ 4, 6, 4, 6 });
                StackPanel left;
                left.Spacing(2);
                TextBlock lbl;
                lbl.Text(commands[i].label);
                lbl.FontWeight(Microsoft::UI::Text::FontWeights::SemiBold());
                TextBlock hint;
                hint.Text(commands[i].group + L" · " + commands[i].hint);
                hint.FontSize(12);
                hint.Opacity(0.7);
                left.Children().Append(lbl);
                left.Children().Append(hint);
                row.Children().Append(left);
                listView.Items().Append(row);
            }
            if (!visibleIndices.empty())
            {
                listView.SelectedIndex(0);
            }
        };

        populate(L"");

        std::function<void()> pendingAction;
        auto executeIndex = [&](int idx) {
            if (idx >= 0 && static_cast<size_t>(idx) < visibleIndices.size())
            {
                pendingAction = commands[visibleIndices[static_cast<size_t>(idx)]].run;
                dialog.Hide();
            }
        };

        searchBox.TextChanged([&](auto&&, auto&&) {
            populate(searchBox.Text().c_str());
        });

        searchBox.KeyDown([&](IInspectable const&, KeyRoutedEventArgs const& e) {
            if (visibleIndices.empty()) return;
            const int count = static_cast<int>(visibleIndices.size());
            int cur = listView.SelectedIndex();
            if (e.Key() == VirtualKey::Down)
            {
                listView.SelectedIndex((cur + 1) % count);
                e.Handled(true);
            }
            else if (e.Key() == VirtualKey::Up)
            {
                listView.SelectedIndex((cur - 1 + count) % count);
                e.Handled(true);
            }
            else if (e.Key() == VirtualKey::Enter)
            {
                executeIndex(cur >= 0 ? cur : 0);
                e.Handled(true);
            }
        });

        listView.ItemClick([&](IInspectable const&, ItemClickEventArgs const& e) {
            uint32_t idx = 0;
            if (listView.Items().IndexOf(e.ClickedItem(), idx))
            {
                executeIndex(static_cast<int>(idx));
            }
        });

        panel.Children().Append(searchBox);
        panel.Children().Append(listView);
        dialog.Content(panel);

        dialog.Opened([searchBox](auto&&, auto&&) {
            searchBox.Focus(FocusState::Programmatic);
        });

        co_await dialog.ShowAsync();
        paletteOpen_ = false;
        if (pendingAction)
        {
            pendingAction();
        }
    }

    void MainWindow::OnNavSelectionChanged(NavigationView const&, NavigationViewSelectionChangedEventArgs const& args)
    {
        if (auto item = args.SelectedItemContainer())
        {
            if (auto tag = item.Tag().try_as<hstring>())
            {
                const bool toSettings = (*tag == L"settings");
                StatusView().Visibility(toSettings ? Visibility::Collapsed : Visibility::Visible);
                SettingsView().Visibility(toSettings ? Visibility::Visible : Visibility::Collapsed);
            }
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

    void MainWindow::OnManualLightClick(IInspectable const&, RoutedEventArgs const&)
    {
        SwitchTheme(true);
    }

    void MainWindow::OnManualDarkClick(IInspectable const&, RoutedEventArgs const&)
    {
        SwitchTheme(false);
    }

    void MainWindow::OnRefreshStatusClick(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshAll(false);
        ShowNotification(L"已刷新", L"状态数据已更新。", InfoBarSeverity::Informational);
    }

    void MainWindow::OnRefreshLocationClick(IInspectable const&, RoutedEventArgs const&)
    {
        RefreshLocation();
    }

    void MainWindow::OnAuthorizeClick(IInspectable const&, RoutedEventArgs const&)
    {
        LaunchAuthorizer();
    }

    void MainWindow::OnSaveSettingsClick(IInspectable const&, RoutedEventArgs const&)
    {
        SaveSettings();
    }

    void MainWindow::OnSettingsFieldChanged(IInspectable const&, RoutedEventArgs const&)
    {
        if (loadingSettings_) return;
        settingsDirty_ = true;
        UpdateCoordinateControls();
    }

    void MainWindow::OnLocationModeChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (loadingSettings_) return;
        settingsDirty_ = true;
        UpdateCoordinateControls();
    }

    void MainWindow::OnCoordinateTextChanged(IInspectable const&, TextChangedEventArgs const&)
    {
        if (loadingSettings_) return;
        settingsDirty_ = true;
    }

    void MainWindow::OnOffsetValueChanged(NumberBox const&, NumberBoxValueChangedEventArgs const&)
    {
        if (loadingSettings_) return;
        settingsDirty_ = true;
    }
}
