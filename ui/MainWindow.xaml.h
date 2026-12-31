#pragma once

#include "MainWindow.g.h"
#include "MainWindow.xaml.g.h"
#include "settings.h"

namespace winrt::GeoDarkUI::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();
        explicit MainWindow(bool startInGeneral);

        void OnNavSelectionChanged(
            Microsoft::UI::Xaml::Controls::NavigationView const& sender,
            Microsoft::UI::Xaml::Controls::NavigationViewSelectionChangedEventArgs const& args);
        void OnOpenPaletteClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnCommandPaletteAccelerator(
            Microsoft::UI::Xaml::Input::KeyboardAccelerator const& sender,
            Microsoft::UI::Xaml::Input::KeyboardAcceleratorInvokedEventArgs const& args);
        void OnOpenPageClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnManualLightClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnManualDarkClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshStatusClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshLocationClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnAuthorizeClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnThemeAutoToggled(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnWallpaperEnabledToggled(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnLockScreenSyncToggled(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPickDayImageClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPickNightImageClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRetryWallpaperClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRetryLockScreenClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnLocationModeChanged(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);
        void OnCoordinateTextChanged(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::Controls::TextChangedEventArgs const& args);
        void OnOffsetValueChanged(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs const& args);
        void OnApplyScheduleClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnStartupToggled(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenRepositoryClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);

    private:
        enum class Page { Overview, Appearance, Schedule, Diagnostics, General };

        void ConfigureWindow();
        void ApplyWindowTheme(bool dark);
        Page InitialPage() const;
        winrt::hstring PageTag(Page page) const;
        Page PageFromTag(winrt::hstring const& tag) const;
        Microsoft::UI::Xaml::Controls::NavigationViewItem NavItemFor(Page page);
        void SelectNavItem(Page page);
        void SwitchPage(Page page);
        void RequestNavigation(Page page);
        void UpdatePollTimer();
        void RefreshCurrentPage();
        void RefreshOverview();
        void RefreshAppearance();
        void RefreshSchedule();
        void RefreshDiagnostics();
        void RefreshGeneral();
        void RefreshSidebar();
        void UpdateCoordinateControls();
        void RefreshSelectedImages();
        void LoadAppearanceFromConfig();
        void LoadScheduleFromConfig();
        bool CommitAppearance(bool retryWallpaper, bool retryLockscreen);
        bool ApplySchedule();
        void ResetScheduleDraft();
        void MarkScheduleDirty();
        bool ConfirmSavingFailure(geodark::ConfigUpdateResult result);
        void ShowNotification(
            winrt::hstring const& title,
            winrt::hstring const& message,
            Microsoft::UI::Xaml::Controls::InfoBarSeverity severity);
        void SwitchTheme(bool light);
        void RefreshLocation();
        void LaunchAuthorizer();
        void EnsureCore();
        bool ScheduleOwnedFieldsEqual(const geodark::Config& left,
                                      const geodark::Config& right) const;
        bool AppearanceOwnedFieldsEqual(const geodark::Config& left,
                                        const geodark::Config& right) const;
        winrt::fire_and_forget ShowCommandPaletteAsync();
        winrt::fire_and_forget PickBackgroundAsync(bool day);
        winrt::fire_and_forget ConfirmLeaveScheduleAsync(Page target, bool closeAfter);
        winrt::fire_and_forget ConfirmLockScreenAsync();
        winrt::fire_and_forget OpenRepositoryAsync(bool codeberg);

        HWND hwnd_{ nullptr };
        Microsoft::UI::Dispatching::DispatcherQueueTimer pollTimer_{ nullptr };
        Microsoft::UI::Dispatching::DispatcherQueueTimer toastTimer_{ nullptr };
        Page currentPage_{ Page::Overview };
        bool startInGeneral_{ false };
        bool navigationGuard_{ false };
        bool navigationInProgress_{ false };
        bool loadingAppearance_{ false };
        bool loadingSchedule_{ false };
        bool loadingGeneral_{ false };
        bool scheduleDirty_{ false };
        bool windowMinimized_{ false };
        bool allowClose_{ false };
        bool paletteOpen_{ false };
        int lastThemeApps_{ -1 };
        std::wstring selectedDayPath_;
        std::wstring selectedNightPath_;
        geodark::Config appearanceBase_;
        geodark::Config scheduleBase_;
    };
}

namespace winrt::GeoDarkUI::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
