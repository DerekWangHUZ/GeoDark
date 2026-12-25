#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"
#include "XamlMetaDataProvider.h"
#if __has_include("XamlMetaDataProvider.g.cpp")
#include "XamlMetaDataProvider.g.cpp"
#endif

using namespace winrt;
using namespace Microsoft::UI::Xaml;

namespace winrt::GeoDarkUI::implementation
{
    App::App()
    {
#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& e)
        {
            if (IsDebuggerPresent())
            {
                auto errorMessage = e.Message();
                __debugbreak();
            }
        });
#endif
    }

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        bool startInSettings = false;
        int argc = 0;
        if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc))
        {
            for (int i = 0; i < argc; ++i)
            {
                if (wcscmp(argv[i], L"--settings") == 0)
                {
                    startInSettings = true;
                    break;
                }
            }
            LocalFree(argv);
        }

        window_ = make<MainWindow>(startInSettings);
        window_.Activate();
    }
}
