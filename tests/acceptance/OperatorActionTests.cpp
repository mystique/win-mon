#include "app/TrayMessageWindow.h"
#include "settings/OperatorSettings.h"
#include "platform/LaunchAtLogin.h"
#include "support/IsolatedRegistry.h"
#include "support/WindowsFixtures.h"
#include <shellapi.h>

namespace
{
class OperatorFixture
{
public:
    OperatorFixture()
    {
        REQUIRE(settings::SetTaskbarTextVisible(false));
        REQUIRE(settings::SetTrayIconVisible(true));
        REQUIRE(settings::SetFloatingDisplayEnabled(true));
        if (!host.Initialize())
        {
            host.Shutdown();
            FAIL("Desktop host initialization failed");
        }
    }

    ~OperatorFixture()
    {
        host.Shutdown();
        test::DispatchMessages();
    }

    HWND body() const
    {
        HWND found = nullptr;
        EnumWindows(
            [](HWND window, LPARAM parameter) -> BOOL {
                DWORD process = 0;
                GetWindowThreadProcessId(window, &process);
                const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
                if (process == GetCurrentProcessId() && (style & WS_EX_LAYERED) &&
                    !(style & WS_EX_TRANSPARENT) && ::GetWindow(window, GW_OWNER))
                {
                    *reinterpret_cast<HWND*>(parameter) = window;
                    return FALSE;
                }

                return TRUE;
            },
            reinterpret_cast<LPARAM>(&found));
        REQUIRE(found != nullptr);

        return found;
    }

    bool HasTrayIcon() const
    {
        NOTIFYICONIDENTIFIER icon{sizeof(icon)};
        icon.hWnd = host.GetSafeHwnd();
        icon.uID = 1;
        RECT bounds{};
        return SUCCEEDED(Shell_NotifyIconGetRect(&icon, &bounds));
    }

    test::IsolatedRegistry registry;
    TrayMessageWindow host;
};
} // namespace

TEST_CASE_METHOD(OperatorFixture,
                 "Floating menu commands roll back actual windows when persistence fails",
                 "[acceptance][settings]")
{
    const auto window = body();
    const auto shadow = ::GetWindow(window, GW_OWNER);
    const auto before = test::Width(window);
    test::RegistryWriteBlock deny(L"Software\\Win Mon");
    host.ExecuteOperatorAction({winmon::OperatorActionKind::HideFloatingText});

    CHECK(host.MenuToggles().floatingTextVisible);
    CHECK(settings::IsFloatingTextVisible());
    REQUIRE(test::PumpUntil(
        [&] {
            return test::Width(window) == before && test::Width(shadow) == before;
        },
        2000));
    host.ExecuteOperatorAction({winmon::OperatorActionKind::HideFloatingCharts});

    CHECK(host.MenuToggles().floatingChartsVisible);
    CHECK(settings::AreFloatingChartsVisible());

    host.ExecuteOperatorAction({winmon::OperatorActionKind::SetFloatingDisplayOpacity, 40});

    CHECK(host.MenuToggles().floatingDisplayOpacity == 100);
    CHECK(settings::GetFloatingDisplayOpacity() == 100);
}

TEST_CASE_METHOD(OperatorFixture, "Floating double clicks persist through the real command handler",
                 "[acceptance][settings]")
{
    const auto window = body();
    const int center = MulDiv(27, GetDpiForWindow(window), 96);
    {
        test::RegistryWriteBlock deny(L"Software\\Win Mon");
        ::SendMessageW(window, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(center, center));
        CHECK(host.MenuToggles().floatingTextVisible);
        CHECK(host.MenuToggles().floatingChartsVisible);
    }
    ::SendMessageW(window, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(center, center));
    CHECK_FALSE(host.MenuToggles().floatingTextVisible);
    CHECK_FALSE(settings::IsFloatingTextVisible());
    CHECK(host.MenuToggles().floatingChartsVisible);
}

TEST_CASE_METHOD(OperatorFixture, "Temporary tray fallback preserves the saved hidden preference",
                 "[acceptance][access]")
{
    host.ExecuteOperatorAction({winmon::OperatorActionKind::HideTrayIcon});

    REQUIRE_FALSE(settings::IsTrayIconVisible());
    REQUIRE_FALSE(HasTrayIcon());
    ::ShowWindow(body(), SW_HIDE);
    host.SendMessageW(WM_THEMECHANGED);

    CHECK(HasTrayIcon());
    CHECK_FALSE(settings::IsTrayIconVisible());
    CHECK_FALSE(host.MenuToggles().trayIconVisible);

    host.ExecuteOperatorAction({winmon::OperatorActionKind::ShowFloatingDisplay});

    CHECK(host.MenuToggles().floatingDisplayAvailable);
    CHECK_FALSE(HasTrayIcon());
    CHECK_FALSE(settings::IsTrayIconVisible());
}

TEST_CASE_METHOD(OperatorFixture, "Commands reject closing the last currently available menu entry",
                 "[acceptance][access]")
{
    host.ExecuteOperatorAction({winmon::OperatorActionKind::HideTrayIcon});
    host.ExecuteOperatorAction({winmon::OperatorActionKind::HideFloatingDisplay});

    CHECK(host.MenuToggles().floatingDisplayAvailable);
    CHECK(settings::IsFloatingDisplayEnabled());
}

TEST_CASE_METHOD(OperatorFixture, "Reopening the floating display restores the saved desktop point",
                 "[acceptance][settings]")
{
    const auto bounds = test::WindowBounds(body());
    const POINT point{bounds.left - 8, bounds.top + 8};
    host.ExecuteOperatorAction({winmon::OperatorActionKind::HideFloatingDisplay});

    REQUIRE_FALSE(host.MenuToggles().floatingDisplayAvailable);
    REQUIRE(settings::SetFloatingDisplayPosition(point));

    host.ExecuteOperatorAction({winmon::OperatorActionKind::ShowFloatingDisplay});

    REQUIRE(host.MenuToggles().floatingDisplayAvailable);

    const auto restored = test::WindowBounds(body());

    CHECK(restored.left == point.x);
    CHECK(restored.top == point.y);

    POINT saved{};

    REQUIRE(settings::GetFloatingDisplayPosition(saved));
    CHECK(saved.x == point.x);
    CHECK(saved.y == point.y);
}

TEST_CASE_METHOD(OperatorFixture,
                 "Sign-in menu actions use the ordinary registration without elevation",
                 "[acceptance][sign-in]")
{
    using Kind = winmon::OperatorActionKind;
    REQUIRE_FALSE(host.MenuToggles().runAsAdministrator);
    REQUIRE_FALSE(host.MenuToggles().startAtSignInEnabled);

    host.ExecuteOperatorAction({Kind::EnableStartAtSignIn});
    CHECK(host.MenuToggles().startAtSignInEnabled);
    CHECK(autostart::Query(false) == true);
    CHECK_FALSE(settings::IsRunAsAdministrator());

    host.ExecuteOperatorAction({Kind::DisableStartAtSignIn});
    CHECK_FALSE(host.MenuToggles().startAtSignInEnabled);
    CHECK(autostart::Query(false) == false);
    CHECK_FALSE(settings::IsRunAsAdministrator());
}

TEST_CASE_METHOD(OperatorFixture, "Hidden taskbar settings preserve the last content group",
                 "[acceptance][settings]")
{
    using Kind = winmon::OperatorActionKind;
    host.ExecuteOperatorAction({Kind::ShowTaskbarCpu});
    host.ExecuteOperatorAction({Kind::HideTaskbarMemory});
    host.ExecuteOperatorAction({Kind::HideTaskbarRates});
    host.ExecuteOperatorAction({Kind::HideTaskbarCpu});

    const auto live = host.MenuToggles();
    CHECK(live.cpuVisible);
    CHECK_FALSE(live.taskbarRatesVisible);
    CHECK_FALSE(live.taskbarMemoryVisible);
    CHECK(settings::IsTaskbarCpuVisible());
    CHECK_FALSE(settings::IsTaskbarRatesVisible());
    CHECK_FALSE(settings::IsTaskbarMemoryVisible());

    host.ExecuteOperatorAction({Kind::EnableTaskbarContextMenu});
    REQUIRE(settings::IsTaskbarContextMenuEnabled());
    test::RegistryWriteBlock deny(L"Software\\Win Mon");
    host.ExecuteOperatorAction({Kind::DisableTaskbarContextMenu});
    CHECK(host.MenuToggles().taskbarContextMenuEnabled);
    CHECK(settings::IsTaskbarContextMenuEnabled());
}

TEST_CASE_METHOD(OperatorFixture, "Each content command persists only its selected group",
                 "[acceptance][settings]")
{
    using Kind = winmon::OperatorActionKind;
    const auto check = [&](RateStrip::Content expected) {
        const auto live = host.MenuToggles();
        const auto saved = settings::LoadStartupToggles(live.gpuAvailable);
        CHECK(live.taskbarRatesVisible == expected.rates);
        CHECK(live.taskbarMemoryVisible == expected.memory);
        CHECK(live.cpuVisible == expected.cpu);
        CHECK(live.gpuVisible == expected.gpu);
        CHECK(saved.taskbarRatesVisible == expected.rates);
        CHECK(saved.taskbarMemoryVisible == expected.memory);
        CHECK(saved.cpuVisible == expected.cpu);
        CHECK(saved.gpuVisible == expected.gpu);
    };

    const RateStrip::Content initial{.rates = true, .memory = true, .gpu = false, .cpu = false};
    host.ExecuteOperatorAction({Kind::HideTaskbarRates});
    check({.rates = false, .memory = true, .gpu = false, .cpu = false});
    host.ExecuteOperatorAction({Kind::ShowTaskbarRates});
    host.ExecuteOperatorAction({Kind::HideTaskbarMemory});
    check({.rates = true, .memory = false, .gpu = false, .cpu = false});
    host.ExecuteOperatorAction({Kind::ShowTaskbarMemory});
    host.ExecuteOperatorAction({Kind::ShowTaskbarCpu});
    check({.rates = true, .memory = true, .gpu = false, .cpu = true});
    host.ExecuteOperatorAction({Kind::HideTaskbarCpu});
    check(initial);

    const bool available = host.MenuToggles().gpuAvailable;
    CAPTURE(available);
    host.ExecuteOperatorAction({Kind::ShowTaskbarGpu});
    check({.rates = true, .memory = true, .gpu = available, .cpu = false});
    host.ExecuteOperatorAction({Kind::HideTaskbarGpu});
    check(initial);
}
