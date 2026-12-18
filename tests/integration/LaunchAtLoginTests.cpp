#include "app/PrivilegeRestart.h"
#include "platform/LaunchAtLogin.h"
#include "settings/OperatorSettings.h"
#include "support/IsolatedRegistry.h"

namespace
{
constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}

TEST_CASE("Administrator preference does not enable sign-in startup",
          "[integration][registry][sign-in]")
{
    test::IsolatedRegistry registry;

    CHECK_FALSE(autostart::IsEnabled(false));
    CHECK_FALSE(settings::IsRunAsAdministrator());
    REQUIRE(privilege::SavePreference(true));
    CHECK(settings::IsRunAsAdministrator());
    CHECK_FALSE(autostart::IsEnabled(false));
}

TEST_CASE("Sign-in registration quotes the executable and preserves other entries",
          "[integration][registry][sign-in]")
{
    test::IsolatedRegistry registry;
    const wchar_t other[] = L"unrelated.exe";
    test::WriteValue(runKey, L"Other App", REG_SZ, other, sizeof(other));

    CHECK_FALSE(autostart::IsEnabled(false));
    REQUIRE(autostart::Enable(false));
    CHECK(autostart::IsEnabled(false));
    wchar_t actual[MAX_PATH + 3]{};
    wchar_t executable[MAX_PATH]{};
    DWORD size = sizeof(actual);
    DWORD type = 0;

    REQUIRE(RegGetValueW(HKEY_CURRENT_USER, runKey, L"Win Mon", RRF_RT_REG_SZ, &type, actual,
                         &size) == ERROR_SUCCESS);
    REQUIRE(GetModuleFileNameW(nullptr, executable, MAX_PATH) > 0);
    CHECK(std::wstring(actual) == L"\"" + std::wstring(executable) + L"\"");
    CHECK(type == REG_SZ);
    REQUIRE(autostart::Disable(false));
    CHECK_FALSE(autostart::IsEnabled(false));
    CHECK(autostart::Disable(false));
    size = sizeof(actual);

    REQUIRE(RegGetValueW(HKEY_CURRENT_USER, runKey, L"Other App", RRF_RT_REG_SZ, nullptr, actual,
                         &size) == ERROR_SUCCESS);
    CHECK(std::wstring(actual) == other);
}

TEST_CASE("Sign-in registration reports denied writes without changing the entry",
          "[integration][registry][sign-in]")
{
    test::IsolatedRegistry registry;
    const wchar_t other[] = L"unrelated.exe";
    test::WriteValue(runKey, L"Other App", REG_SZ, other, sizeof(other));

    SECTION("Enabling fails without creating a value")
    {
        test::RegistryWriteBlock deny(runKey);

        CHECK_FALSE(autostart::Enable(false));
        CHECK_FALSE(autostart::IsEnabled(false));
    }
    SECTION("Disabling fails without removing the saved value")
    {
        REQUIRE(autostart::Enable(false));
        test::RegistryWriteBlock deny(runKey);

        CHECK_FALSE(autostart::Disable(false));
        CHECK(autostart::IsEnabled(false));
    }
}

TEST_CASE("Denied administrator preference writes leave ordinary sign-in disabled",
          "[integration][registry][sign-in]")
{
    test::IsolatedRegistry registry;
    REQUIRE(settings::SetRunAsAdministrator(false));
    test::RegistryWriteBlock deny(L"Software\\Win Mon");

    CHECK_FALSE(privilege::SavePreference(true));
    CHECK_FALSE(settings::IsRunAsAdministrator());
    CHECK(autostart::Query(false) == false);
}
