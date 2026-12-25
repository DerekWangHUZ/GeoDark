#pragma once

#include "MainWindow.g.h"
#include "MainWindow.xaml.g.h"

namespace winrt::GeoDarkUI::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();
        explicit MainWindow(bool startInSettings);

        void OnNavSelectionChanged(
            Microsoft::UI::Xaml::Controls::NavigationView const& sender,
            Microsoft::UI::Xaml::Controls::NavigationViewSelectionChangedEventArgs const& args);
        void OnOpenPaletteClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnCommandPaletteAccelerator(
            Microsoft::UI::Xaml::Input::KeyboardAccelerator const& sender,
            Microsoft::UI::Xaml::Input::KeyboardAcceleratorInvokedEventArgs const& args);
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
        void OnSaveSettingsClick(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnSettingsFieldChanged(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnLocationModeChanged(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);
        void OnCoordinateTextChanged(
            Windows::Foundation::IInspectable const& sender,
            Microsoft::UI::Xaml::Controls::TextChangedEventArgs const& args);
        void OnOffsetValueChanged(
            Microsoft::UI::Xaml::Controls::NumberBox const& sender,
            Microsoft::UI::Xaml::Controls::NumberBoxValueChangedEventArgs const& args);

    private:
        void ConfigureWindow();
        void ApplyWindowTheme(bool dark);
        void SwitchView(bool toSettings);
        void RefreshAll(bool forceSyncSettings);
        void UpdateCoordinateControls();
        void SwitchTheme(bool light);
        void RefreshLocation();
        void LaunchAuthorizer();
        void SaveSettings();
        void ShowNotification(
            winrt::hstring const& title,
            winrt::hstring const& message,
            Microsoft::UI::Xaml::Controls::InfoBarSeverity severity);
        winrt::fire_and_forget ShowCommandPaletteAsync();

        HWND hwnd_{ nullptr };
        Microsoft::UI::Dispatching::DispatcherQueueTimer pollTimer_{ nullptr };
        Microsoft::UI::Dispatching::DispatcherQueueTimer toastTimer_{ nullptr };
        bool startInSettings_{ false };
        bool loadingSettings_{ false };
        bool settingsDirty_{ false };
        bool paletteOpen_{ false };
        int lastThemeApps_{ -1 };
    };
}

namespace winrt::GeoDarkUI::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
