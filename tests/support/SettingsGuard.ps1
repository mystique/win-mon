# The snapshot belongs to the supervising process. The UI worker can time out or crash.
function Save-TestSettings([string]$Path, [string]$Snapshot, [string[]]$Names) {
    $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($Path)
    $values = @{}
    try {
        $existing = @()
        if ($key) {
            $existing = $key.GetValueNames()
        }
        foreach ($name in $Names) {
            if ($name -in $existing) {
                $options = [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames
                $kind = $key.GetValueKind($name)
                $value = $key.GetValue($name, $null, $options)
                # RegistryKey cannot round-trip malformed integer lengths as integers.
                if ($null -eq $value -or $kind -eq 'Unknown' -or
                    ($kind -eq 'DWord' -and $value -isnot [int]) -or
                    ($kind -eq 'QWord' -and $value -isnot [long])) {
                    throw "Cannot back up $name"
                }
                $values[$name] = @{
                    Kind = [int]$kind
                    Data = $value
                }
            }
        }
    }
    finally {
        ${key}?.Dispose()
    }

    $state = @{
        Path = $Path
        Existed = $null -ne $key
        Names = $Names
        Values = $values
    }
    $state | Export-Clixml -LiteralPath "$Snapshot.tmp" -Depth 6
    [IO.File]::Move("$Snapshot.tmp", $Snapshot)
}

function Restore-TestSettings([string]$Path, [string]$Snapshot, [string[]]$Names) {
    if (-not (Test-Path -LiteralPath $Snapshot)) {
        return
    }

    $state = Import-Clixml -LiteralPath $Snapshot
    if ($state.Path -ne $Path -or $state.Values -isnot [Collections.IDictionary] -or
        $state.Existed -isnot [bool] -or -not $state.Names -or
        (Compare-Object $state.Names $Names)) {
        throw 'Invalid registry snapshot or unexpected settings list'
    }

    $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($Path)
    try {
        foreach ($name in $Names) {
            if (-not $state.Values.ContainsKey($name)) {
                $key.DeleteValue($name, $false)
                continue
            }

            $saved = $state.Values[$name]
            $kind = [Microsoft.Win32.RegistryValueKind]$saved.Kind
            $data = $saved.Data
            if ($kind -eq 'MultiString') {
                $data = [string[]]$data
            }
            $key.SetValue($name, $data, $kind)
        }
        $empty = $key.ValueCount -eq 0 -and $key.SubKeyCount -eq 0
    }
    finally {
        $key.Dispose()
    }

    if (-not $state.Existed -and $empty) {
        [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey($Path, $false)
    }
    [IO.File]::Delete($Snapshot)
}

function Invoke-DesktopWorker([string[]]$Arguments, [int]$TimeoutMs) {
    $start = [Diagnostics.ProcessStartInfo]::new((Join-Path $PSHOME 'pwsh.exe'))
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    foreach ($arg in @('-NoProfile', '-NonInteractive') + $Arguments) {
        $start.ArgumentList.Add($arg)
    }

    $worker = [Diagnostics.Process]::Start($start)
    try {
        if (-not $worker.WaitForExit($TimeoutMs)) {
            $worker.Kill($true)
            if (-not $worker.WaitForExit(5000)) {
                throw 'Desktop worker did not stop'
            }
            throw [TimeoutException]::new('Desktop worker timed out')
        }
        if ($worker.ExitCode -ne 0) {
            throw "Desktop worker failed with exit code $($worker.ExitCode)"
        }
    }
    finally {
        $worker.Dispose()
    }
}
