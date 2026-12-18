param(
    [Parameter(Mandatory)][string]$Executable,
    [switch]$Recover
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../support/SettingsGuard.ps1')

$keyPath = 'Software\Win Mon'
$enabled = @(
    'TaskbarContextMenuEnabled', 'TaskbarTextVisible', 'TrayIconVisible', 'FloatingDisplayVisible',
    'FloatingTextVisible', 'FloatingChartsVisible', 'TaskbarRatesVisible'
)
$disabled = @('TaskbarDisplayPosition', 'RunAsAdministrator')
$names = $enabled + $disabled + @('FloatingDisplayPosition', 'FloatingDisplayOpacity')
$snapshot = Join-Path $env:LOCALAPPDATA 'WinMon-Acceptance.clixml'
$lock = [Threading.Mutex]::new($false, 'Local\WinMon.ApplicationLifecycle')
$owned = $false
try {
    try {
        $owned = $lock.WaitOne(0)
    }
    catch [Threading.AbandonedMutexException] {
        $owned = $true
    }
    if (-not $owned) {
        throw 'Another desktop acceptance test owns these settings'
    }

    # CTest also invokes recovery independently if the supervisor is terminated.
    Restore-TestSettings $keyPath $snapshot $names
    if ($Recover) {
        return
    }
    if (-not (Test-Path -LiteralPath $Executable)) {
        throw "Executable not found: $Executable"
    }
    if (Get-Process WinMon -ErrorAction SilentlyContinue) {
        throw 'Exit the running Win Mon before desktop acceptance testing.'
    }

    Save-TestSettings $keyPath $snapshot $names
    try {
        $dword = [Microsoft.Win32.RegistryValueKind]::DWord
        $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($keyPath)
        try {
            foreach ($name in $enabled) {
                $key.SetValue($name, 1, $dword)
            }
            foreach ($name in $disabled) {
                $key.SetValue($name, 0, $dword)
            }
            $key.SetValue('FloatingDisplayOpacity', 100, $dword)
            [byte[]]$point = [BitConverter]::GetBytes(100) + [BitConverter]::GetBytes(120)
            $binary = [Microsoft.Win32.RegistryValueKind]::Binary
            $key.SetValue('FloatingDisplayPosition', $point, $binary)
        } finally {
            $key.Dispose()
        }

        $script = Join-Path $PSScriptRoot 'application-lifecycle.ps1'
        $arguments = @('-File', $script, '-Executable', $Executable, '-Snapshot', $snapshot)
        Invoke-DesktopWorker $arguments 45000
    }
    finally {
        Restore-TestSettings $keyPath $snapshot $names
    }
}
finally {
    if ($owned) {
        $lock.ReleaseMutex()
    }
    $lock.Dispose()
}
