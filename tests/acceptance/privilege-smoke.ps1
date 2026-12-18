param([Parameter(Mandatory)][string]$Executable)

$ErrorActionPreference = 'Stop'
$Executable = [System.IO.Path]::GetFullPath($Executable)
$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'Run this observer from an elevated developer shell in a disposable test account.'
}

Add-Type -Path (Join-Path $PSScriptRoot 'WinMonNative.cs')

# Only the operator interacts with the application and the UAC desktop.
$service = New-Object -ComObject Schedule.Service
$service.Connect()
$root = $service.GetFolder('\')
$taskName = "Win Mon - $($identity.User.Value)"
$runKey = 'Software\Microsoft\Windows\CurrentVersion\Run'
$productKey = 'Software\Win Mon'
$expectedRun = '"' + $Executable + '"'

function Get-RegistrationState {
    $instances = @(Get-Process -Name WinMon -ErrorAction SilentlyContinue)
    if ($instances.Count -ne 1 -or $instances[0].Path -ne $Executable) {
        return
    }

    $task = $root.GetTasks(1) | Where-Object Name -eq $taskName
    $run = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($runKey)
    $product = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($productKey)
    try {
        $command = ${run}?.GetValue('Win Mon')
        $administrator = ${product}?.GetValue('RunAsAdministrator', 0) -eq 1
    }
    finally {
        ${run}?.Dispose()
        ${product}?.Dispose()
    }

    $mode = 'transition'
    if (-not $administrator -and $null -eq $task) {
        if ($null -eq $command) {
            $mode = 'off'
        }
        elseif ($command -eq $expectedRun) {
            $mode = 'ordinary'
        }
    }
    elseif ($administrator -and $null -eq $command -and $task.Enabled) {
        $definition = $task.Definition
        $actions = $definition.Actions
        $triggers = $definition.Triggers
        if ($triggers.Count -ne 1 -or $triggers.Item(1).Type -ne 9) {
            throw 'Expected one logon trigger'
        }
        $user = $triggers.Item(1).UserId
        if ($user -and $user -notlike 'S-1-*') {
            $account = [Security.Principal.NTAccount]::new($user)
            $user = $account.Translate([Security.Principal.SecurityIdentifier]).Value
        }

        if ($definition.Principal.RunLevel -eq 1 -and
            $user -eq $identity.User.Value -and
            $actions.Count -eq 1 -and $actions.Item(1).Path -eq $Executable) {
            $mode = 'elevated'
        }
    }

    $instance = $instances[0]
    $processId = $instance.Id
    try {
        $expectedElevation = $mode -eq 'elevated'
        $sid = $identity.User.Value
        if (-not [WinMonNative]::MatchesIdentity($instance, $sid, $expectedElevation)) {
            $mode = 'transition'
        }
    }
    catch {
        if ($instance.HasExited) {
            return
        }
        throw
    }
    finally {
        $instance.Dispose()
    }

    return [pscustomobject]@{
        Mode = $mode
        ProcessId = $processId
    }
}

function Wait-Registration([string]$Mode, [int]$PreviousId, [bool]$Restart) {
    $deadline = [Environment]::TickCount64 + 60000
    do {
        $state = Get-RegistrationState
        if ($state.Mode -eq $Mode -and ($state.ProcessId -ne $PreviousId) -eq $Restart) {
            return $state.ProcessId
        }
        Start-Sleep -Milliseconds 250
    } while ([Environment]::TickCount64 -lt $deadline)

    throw "Expected $Mode registration with restart=$Restart. Last observation was $state"
}

$initial = Get-RegistrationState
if ($initial.Mode -ne 'off') {
    throw 'Start the tested build in ordinary mode with both sign-in registrations absent.'
}

Write-Host 'Enable Start at Sign-in.'
$ordinary = Wait-Registration 'ordinary' $initial.ProcessId $false
Write-Host 'Enable Run as administrator and approve the same-account UAC prompt.'
$elevated = Wait-Registration 'elevated' $ordinary $true
Write-Host 'Disable Run as administrator.'
$restored = Wait-Registration 'ordinary' $elevated $true
Write-Host 'Disable Start at Sign-in.'
[void](Wait-Registration 'off' $restored $false)
