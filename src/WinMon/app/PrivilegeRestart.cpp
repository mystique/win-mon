// SPDX-License-Identifier: MIT
#include "app/PrivilegeRestart.h"
#include "platform/LaunchAtLogin.h"
#include "platform/ProcessIdentity.h"
#include "settings/OperatorSettings.h"

#include <atlbase.h>
#include <cstddef>
#include <sddl.h>
#include <shellapi.h>
#include <string_view>
#include <vector>

namespace
{
constexpr wchar_t kRestartArgument[] = L"--winmon-restart";
constexpr wchar_t kEventPrefix[] = L"Local\\WinMon.Restart.";

struct EventNames final
{
    explicit EventNames(const wchar_t* id) : base(std::wstring(kEventPrefix) + id) {}

    std::wstring Ready() const
    {
        return base + L".Ready";
    }

    std::wstring Proceed() const
    {
        return base + L".Proceed";
    }

    std::wstring Cancel() const
    {
        return base + L".Cancel";
    }

    std::wstring base;
};

HANDLE CreateRestartEvent(const std::wstring& name, SECURITY_ATTRIBUTES& security)
{
    HANDLE event = CreateEventW(&security, TRUE, FALSE, name.c_str());
    if (event != nullptr && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle(event);

        return nullptr;
    }

    return event;
}

HANDLE LaunchFromDesktop(const std::wstring& path, const std::wstring& arguments)
{
    DWORD desktopPid = 0;
    GetWindowThreadProcessId(GetShellWindow(), &desktopPid);
    ATL::CHandle parent(OpenProcess(PROCESS_CREATE_PROCESS, FALSE, desktopPid));
    if (!parent)
    {
        return nullptr;
    }

    auto command = L"\"" + path + L"\" " + arguments;
    const auto directory = path.substr(0, path.find_last_of(L'\\') + 1);
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    if (bytes == 0)
    {
        return nullptr;
    }

    std::vector<std::byte> buffer(bytes);
    auto* attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
    if (!InitializeProcThreadAttributeList(attributes, 1, 0, &bytes))
    {
        return nullptr;
    }

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = attributes;
    PROCESS_INFORMATION child{};
    // The Explorer parent supplies the shell's user token for the new process.
    const bool launched =
        UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS, &parent.m_h,
                                  sizeof(parent.m_h), nullptr, nullptr) &&
        CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, FALSE,
                       EXTENDED_STARTUPINFO_PRESENT, nullptr, directory.c_str(),
                       &startup.StartupInfo, &child);
    DeleteProcThreadAttributeList(attributes);
    if (!launched)
    {
        return nullptr;
    }
    CloseHandle(child.hThread);

    return child.hProcess;
}

privilege::IncomingRestart AcceptRestart(int count, wchar_t* const* arguments)
{
    using Result = privilege::IncomingRestart;
    if (count < 2 || std::wstring_view(arguments[1]) != kRestartArgument)
    {
        return Result::Ordinary;
    }
    if (count != 5)
    {
        return Result::Cancelled;
    }

    const std::wstring_view mode(arguments[2]);
    const bool elevated = mode == L"admin";
    const auto actualElevation = process::IsElevated();
    const auto sid = process::UserSid();
    if ((!elevated && mode != L"standard") || actualElevation != elevated || sid.empty() ||
        sid != arguments[4])
    {
        return Result::Cancelled;
    }
    GUID id{};
    wchar_t canonical[39]{};
    if (FAILED(IIDFromString(arguments[3], &id)) ||
        StringFromGUID2(id, canonical, static_cast<int>(std::size(canonical))) == 0)
    {
        return Result::Cancelled;
    }

    const EventNames names(canonical);
    ATL::CHandle ready(OpenEventW(EVENT_MODIFY_STATE, FALSE, names.Ready().c_str()));
    ATL::CHandle proceed(OpenEventW(SYNCHRONIZE, FALSE, names.Proceed().c_str()));
    ATL::CHandle cancel(OpenEventW(SYNCHRONIZE, FALSE, names.Cancel().c_str()));
    if (!ready || !proceed || !cancel || (elevated && !privilege::SavePreference(true)) ||
        !SetEvent(ready))
    {
        return Result::Cancelled;
    }
    const HANDLE decisions[]{cancel, proceed};
    return WaitForMultipleObjects(2, decisions, FALSE, 60000) == WAIT_OBJECT_0 + 1
               ? Result::Ready
               : Result::Cancelled;
}
}

namespace privilege
{
bool SavePreference(bool elevated)
{
    const bool previous = settings::IsRunAsAdministrator();
    if (previous == elevated)
    {
        return true;
    }

    const auto signedIn = autostart::Query(previous);
    if (!signedIn)
    {
        return false;
    }
    if (!*signedIn)
    {
        return settings::SetRunAsAdministrator(elevated);
    }

    const auto existing = autostart::Query(elevated);
    if (!existing || (!*existing && !autostart::Enable(elevated)))
    {
        return false;
    }
    if (settings::SetRunAsAdministrator(elevated) && autostart::Disable(previous))
    {
        return true;
    }
    static_cast<void>(settings::SetRunAsAdministrator(previous));
    if (!*existing)
    {
        static_cast<void>(autostart::Disable(elevated));
    }

    return false;
}

IncomingRestart AcceptRestart()
{
    int count = 0;
    auto** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!arguments)
    {
        return IncomingRestart::Cancelled;
    }

    const auto result = ::AcceptRestart(count, arguments);
    LocalFree(arguments);

    return result;
}

RestartResult Restart(bool elevated, HWND owner, const std::function<void()>& release)
{
    const auto path = process::ExecutablePath();
    const auto sid = process::UserSid();
    GUID id{};
    wchar_t unique[39]{};
    if (path.empty() || sid.empty() || FAILED(CoCreateGuid(&id)) ||
        StringFromGUID2(id, unique, static_cast<int>(std::size(unique))) == 0)
    {
        return RestartResult::Failed;
    }

    const EventNames names(unique);
    const auto arguments = std::wstring(kRestartArgument) +
                           (elevated ? L" admin " : L" standard ") + unique + L" " + sid;
    // A normal replacement must be able to acknowledge an elevated instance's handoff.
    const auto descriptor = L"D:P(A;;GA;;;SY)(A;;GA;;;" + sid + L")S:(ML;;NW;;;ME)";
    PSECURITY_DESCRIPTOR eventDescriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(descriptor.c_str(), SDDL_REVISION_1,
                                                              &eventDescriptor, nullptr))
    {
        return RestartResult::Failed;
    }
    SECURITY_ATTRIBUTES security{sizeof(security), eventDescriptor, FALSE};
    ATL::CHandle ready(CreateRestartEvent(names.Ready(), security));
    ATL::CHandle proceed(CreateRestartEvent(names.Proceed(), security));
    ATL::CHandle cancel(CreateRestartEvent(names.Cancel(), security));
    LocalFree(eventDescriptor);
    if (!ready || !proceed || !cancel)
    {
        return RestartResult::Failed;
    }

    ATL::CHandle child;
    if (elevated)
    {
        const auto directory = path.substr(0, path.find_last_of(L'\\') + 1);
        SHELLEXECUTEINFOW launch{sizeof(launch)};
        launch.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        launch.hwnd = owner;
        launch.lpVerb = L"runas";
        launch.lpFile = path.c_str();
        launch.lpParameters = arguments.c_str();
        launch.lpDirectory = directory.c_str();
        launch.nShow = SW_SHOWNORMAL;
        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(apartment) && apartment != RPC_E_CHANGED_MODE)
        {
            return RestartResult::Failed;
        }
        const BOOL launched = ShellExecuteExW(&launch);
        const DWORD error = launched ? ERROR_SUCCESS : GetLastError();
        if (SUCCEEDED(apartment))
        {
            CoUninitialize();
        }
        if (!launched)
        {
            return error == ERROR_CANCELLED ? RestartResult::Cancelled : RestartResult::Failed;
        }
        child.Attach(launch.hProcess);
    }
    else
    {
        child.Attach(LaunchFromDesktop(path, arguments));
    }

    const HANDLE results[]{child, ready};
    if (!child || WaitForMultipleObjects(2, results, FALSE, INFINITE) != WAIT_OBJECT_0 + 1 ||
        (!elevated && !SavePreference(false)))
    {
        SetEvent(cancel);

        return RestartResult::Failed;
    }
    release();
    SetEvent(proceed);

    return RestartResult::Restarted;
}
}
