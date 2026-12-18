$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '../support/SettingsGuard.ps1')

$id = [guid]::NewGuid().ToString()
$path = "Software\WinMonTests-$id"
$snapshot = Join-Path ([IO.Path]::GetTempPath()) "WinMon-$id.clixml"
$names = @('Admin', 'Point', 'Missing', 'Label', 'Options')
$user = [Microsoft.Win32.Registry]::CurrentUser
try {
    Save-TestSettings $path $snapshot $names
    $user.CreateSubKey($path).Dispose()
    Restore-TestSettings $path $snapshot $names
    if (Test-Path -LiteralPath "HKCU:\$path") {
        throw 'Cleanup left a new key behind'
    }

    $key = $user.CreateSubKey($path)
    try {
        $key.SetValue('Admin', 1)
        $key.SetValue('Point', [byte[]](255, 0, 3, 4))
        $key.SetValue('Other', 'keep')
        $key.SetValue('Label', '%TMP%', [Microsoft.Win32.RegistryValueKind]::ExpandString)
        $key.SetValue('Options', [string[]]('first', 'second'))
    }
    finally {
        $key.Dispose()
    }

    Save-TestSettings $path $snapshot $names
    $key = $user.OpenSubKey($path, $true)
    try {
        $key.SetValue('Admin', 0)
        $key.DeleteValue('Point')
        $key.SetValue('Missing', 1)
        $key.SetValue('Label', 1)
        $key.DeleteValue('Options')
    }
    finally {
        $key.Dispose()
    }

    try {
        Invoke-DesktopWorker @('-Command', '[Threading.Thread]::Sleep(-1)') 500
        throw 'Timeout was not enforced'
    }
    catch [TimeoutException] {
        # A cleanup process has only the on-disk snapshot available.
        Restore-TestSettings $path $snapshot $names
    }
    Restore-TestSettings $path $snapshot $names

    $key = $user.OpenSubKey($path)
    try {
        $raw = [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames
        if ($key.GetValue('Label', $null, $raw) -ne '%TMP%' -or
            $key.GetValueKind('Label') -ne 'ExpandString' -or
            ($key.GetValue('Options') -join ',') -ne 'first,second' -or
            $key.GetValueKind('Options') -ne 'MultiString' -or
            $key.GetValue('Admin') -ne 1 -or $key.GetValueKind('Admin') -ne 'DWord' -or
            $key.GetValueKind('Point') -ne 'Binary' -or
            ($key.GetValue('Point') -join ',') -ne '255,0,3,4' -or
            $null -ne $key.GetValue('Missing') -or $key.GetValue('Other') -ne 'keep' -or
            (Test-Path -LiteralPath $snapshot)) {
            throw 'The saved settings were not restored exactly'
        }
    }
    finally {
        $key.Dispose()
    }
}
finally {
    $user.DeleteSubKey($path, $false)
    [IO.File]::Delete($snapshot)
    [IO.File]::Delete("$snapshot.tmp")
}
