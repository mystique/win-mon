// SPDX-License-Identifier: MIT
#include "platform/AdministratorSignIn.h"
#include "platform/ProcessIdentity.h"

#include <windows.h>
#include <atlbase.h>
#include <atlcomcli.h>
#include <taskschd.h>

namespace
{
struct Apartment final
{
    const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    ~Apartment()
    {
        if (SUCCEEDED(result))
        {
            CoUninitialize();
        }
    }

    bool Ready() const
    {
        return SUCCEEDED(result) || result == RPC_E_CHANGED_MODE;
    }
};

struct SchedulerConnection final
{
    Apartment apartment;
    ATL::CComPtr<ITaskService> service;
    ATL::CComPtr<ITaskFolder> folder;
    std::wstring sid = process::UserSid();
    ATL::CComBSTR name{(L"Win Mon - " + sid).c_str()};

    bool Connect()
    {
        const ATL::CComVariant empty;
        return !sid.empty() && name && apartment.Ready() &&
               SUCCEEDED(service.CoCreateInstance(CLSID_TaskScheduler)) &&
               SUCCEEDED(service->Connect(empty, empty, empty, empty)) &&
               SUCCEEDED(service->GetFolder(ATL::CComBSTR(L"\\"), &folder));
    }
};

bool MissingTask(HRESULT result)
{
    return result == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
}
}

namespace autostart::administrator
{
std::optional<bool> Query()
{
    SchedulerConnection scheduler;
    if (!scheduler.Connect())
    {
        return {};
    }
    ATL::CComPtr<IRegisteredTask> task;
    const HRESULT result = scheduler.folder->GetTask(scheduler.name, &task);
    if (MissingTask(result))
    {
        return false;
    }
    VARIANT_BOOL enabled = VARIANT_FALSE;
    if (FAILED(result) || FAILED(task->get_Enabled(&enabled)))
    {
        return {};
    }

    return enabled == VARIANT_TRUE;
}

bool Enable()
{
    SchedulerConnection scheduler;
    const auto path = process::ExecutablePath();
    if (path.empty() || !scheduler.Connect())
    {
        return false;
    }

    const ATL::CComBSTR user(scheduler.sid.c_str());
    const ATL::CComBSTR executable(path.c_str());
    const ATL::CComBSTR workingDirectory(path.substr(0, path.find_last_of(L'\\') + 1).c_str());
    if (!user || !executable || !workingDirectory)
    {
        return false;
    }

    ATL::CComPtr<ITaskDefinition> definition;
    ATL::CComPtr<IPrincipal> principal;
    ATL::CComPtr<ITaskSettings> settings;
    ATL::CComPtr<ITriggerCollection> triggers;
    ATL::CComPtr<ITrigger> trigger;
    ATL::CComPtr<IActionCollection> actions;
    ATL::CComPtr<IAction> action;
    if (FAILED(scheduler.service->NewTask(0, &definition)) ||
        FAILED(definition->get_Principal(&principal)) || FAILED(principal->put_UserId(user)) ||
        FAILED(principal->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN)) ||
        FAILED(principal->put_RunLevel(TASK_RUNLEVEL_HIGHEST)) ||
        FAILED(definition->get_Settings(&settings)) ||
        FAILED(settings->put_AllowDemandStart(VARIANT_FALSE)) ||
        FAILED(settings->put_ExecutionTimeLimit(ATL::CComBSTR(L"PT0S"))) ||
        FAILED(settings->put_DisallowStartIfOnBatteries(VARIANT_FALSE)) ||
        FAILED(settings->put_StopIfGoingOnBatteries(VARIANT_FALSE)) ||
        FAILED(settings->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW)) ||
        FAILED(definition->get_Triggers(&triggers)) ||
        FAILED(triggers->Create(TASK_TRIGGER_LOGON, &trigger)) ||
        FAILED(definition->get_Actions(&actions)) ||
        FAILED(actions->Create(TASK_ACTION_EXEC, &action)))
    {
        return false;
    }

    const ATL::CComQIPtr<ILogonTrigger> logonTrigger(trigger);
    const ATL::CComQIPtr<IExecAction> execAction(action);
    // Let Explorer establish its taskbar before the tray application starts.
    if (!logonTrigger || !execAction || FAILED(logonTrigger->put_UserId(user)) ||
        FAILED(logonTrigger->put_Delay(ATL::CComBSTR(L"PT5S"))) ||
        FAILED(execAction->put_Path(executable)) ||
        FAILED(execAction->put_WorkingDirectory(workingDirectory)))
    {
        return false;
    }
    const ATL::CComVariant userId(scheduler.sid.c_str());
    const ATL::CComVariant empty;
    ATL::CComPtr<IRegisteredTask> registered;
    return SUCCEEDED(scheduler.folder->RegisterTaskDefinition(
        scheduler.name, definition, TASK_CREATE_OR_UPDATE, userId, empty,
        TASK_LOGON_INTERACTIVE_TOKEN, empty, &registered));
}

bool Disable()
{
    SchedulerConnection scheduler;
    if (!scheduler.Connect())
    {
        return false;
    }
    const HRESULT result = scheduler.folder->DeleteTask(scheduler.name, 0);

    return SUCCEEDED(result) || MissingTask(result);
}
}
