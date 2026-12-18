param([Parameter(Mandatory)][string]$Executable)

$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Executable)) {
    throw "Executable not found: $Executable"
}
if (Get-Process WinMon -ErrorAction SilentlyContinue) {
    throw 'Exit the running Win Mon before desktop acceptance testing.'
}

Add-Type -Path (Join-Path $PSScriptRoot 'WinMonNative.cs')

function Wait-Until([scriptblock]$Condition, [string]$Failure) {
    $deadline = [Environment]::TickCount64 + 5000
    do {
        $value = & $Condition
        if ($value -is [IntPtr]) {
            if ($value -ne [IntPtr]::Zero) {
                return $value
            }
        }
        elseif ($value) {
            return $value
        }
        Start-Sleep -Milliseconds 20
    } while ([Environment]::TickCount64 -lt $deadline)
    throw $Failure
}

function Start-WinMon {
    $script:process = Start-Process -FilePath $Executable -PassThru -WindowStyle Hidden
    if (-not $process.WaitForInputIdle(5000)) {
        throw 'GUI initialization timed out'
    }
    $script:sink = Wait-Until {
        [WinMonNative]::FindTopLevel([uint32]$process.Id, 'Win Mon Message Sink', $null)
    } 'Message sink missing'
    Wait-Until {
        ([WinMonNative]::Strips([uint32]$process.Id)).Count -eq 1
    } 'Expected exactly one taskbar strip' | Out-Null
}

function Open-Menu {
    if (-not [WinMonNative]::PostMessage($sink, 0x8002, [IntPtr]::Zero, [IntPtr]::Zero)) {
        throw 'Cannot request operator menu'
    }
    return Wait-Until {
        [WinMonNative]::FindTopLevel([uint32]$process.Id, $null, '#32768')
    } 'Operator menu missing'
}

function Open-Submenu([string]$Label) {
    $popup = Open-Menu
    [WinMonNative]::ClickMenuLabel($popup, $Label)

    return Wait-Until {
        [WinMonNative]::FindSubmenu([uint32]$process.Id, $popup)
    } "Submenu did not open for $Label"
}

function Wait-MenuClosed {
    Wait-Until {
        [WinMonNative]::FindTopLevel([uint32]$process.Id, $null, '#32768') -eq [IntPtr]::Zero
    } 'Menu did not close' | Out-Null
}

function Assert-FloatingPosition {
    $body = Wait-Until {
        [WinMonNative]::FloatingBody([uint32]$process.Id)
    } 'Floating display missing'
    $bounds = [WinMonNative+Rect]::new()
    if (-not [WinMonNative]::GetWindowRect($body, [ref]$bounds)) {
        throw 'Floating bounds unavailable'
    }

    if ($bounds.left -ne 100 -or $bounds.top -ne 120) {
        throw "Unexpected floating position ($($bounds.left), $($bounds.top))"
    }
}

function Exit-WinMon {
    $popup = Open-Menu
    [WinMonNative]::ClickMenuLabel($popup, 'Exit')
    if (-not $process.WaitForExit(5000) -or $process.ExitCode -ne 0) {
        throw 'Normal Exit did not complete successfully'
    }
    if ([WinMonNative]::FindTopLevel([uint32]$process.Id, $null, $null) -ne [IntPtr]::Zero -or
        ([WinMonNative]::Strips([uint32]$process.Id)).Count -ne 0) {
        throw 'Exit left application windows behind'
    }
}

# Child processes cannot inherit RegOverridePredefKey. Save every setting the real app can write.
$keyPath = 'Software\Win Mon'
$enabled = @(
    'TaskbarContextMenuEnabled', 'TaskbarTextVisible', 'TrayIconVisible', 'FloatingDisplayVisible',
    'FloatingTextVisible', 'FloatingChartsVisible', 'TaskbarRatesVisible'
)
$disabled = @('TaskbarDisplayPosition', 'RunAsAdministrator')
$names = $enabled + $disabled + @('FloatingDisplayPosition', 'FloatingDisplayOpacity')
$before = @{}
$original = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($keyPath)
$keyExisted = $null -ne $original
if ($original) {
    foreach ($name in $names) {
        if ($name -in $original.GetValueNames()) {
            $options = [Microsoft.Win32.RegistryValueOptions]::DoNotExpandEnvironmentNames
            $before[$name] = @{
                Kind = $original.GetValueKind($name)
                Value = $original.GetValue($name, $null, $options)
            }
        }
    }
    $original.Dispose()
}
$process = $null
$duplicate = $null
try {
    $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($keyPath)
    try {
        foreach ($name in $enabled) {
            $key.SetValue($name, 1, [Microsoft.Win32.RegistryValueKind]::DWord)
        }
        foreach ($name in $disabled) {
            $key.SetValue($name, 0, [Microsoft.Win32.RegistryValueKind]::DWord)
        }
        $key.SetValue('FloatingDisplayOpacity', 100, [Microsoft.Win32.RegistryValueKind]::DWord)
        [byte[]]$point = [BitConverter]::GetBytes(100) + [BitConverter]::GetBytes(120)
        $binary = [Microsoft.Win32.RegistryValueKind]::Binary
        $key.SetValue('FloatingDisplayPosition', $point, $binary)
    } finally {
        $key.Dispose()
    }

    Start-WinMon
    Assert-FloatingPosition
    $strip = [WinMonNative]::Strips([uint32]$process.Id)[0]
    if (-not [WinMonNative]::IsWindowVisible($strip)) {
        throw 'Default Right strip is not visible'
    }
    $duplicate = Start-Process -FilePath $Executable -PassThru -WindowStyle Hidden
    if (-not $duplicate.WaitForExit(5000) -or $duplicate.ExitCode -ne 0) {
        throw 'Second instance did not exit successfully'
    }
    if ($process.HasExited -or ([WinMonNative]::Strips([uint32]$process.Id)).Count -ne 1) {
        throw 'Second launch disturbed the first instance'
    }

    $network = Open-Submenu 'Monitored Network'
    [void][WinMonNative]::NetworkChoice($network, 0, $true)
    $selected = [WinMonNative]::NetworkChoice($network, 1, $false)
    [WinMonNative]::ClickMenuLabel($network, $selected)
    Wait-MenuClosed

    $probe = 'WinMon.Acceptance.RecoveryProbe'
    if (-not [WinMonNative]::SetProp($strip, $probe, [IntPtr]1)) {
        throw 'Cannot mark old strip for recovery verification'
    }
    [WinMonNative]::ForgetTestTrayIcon($sink)
    [WinMonNative]::SendAndWait($sink, [WinMonNative]::RegisterWindowMessage('TaskbarCreated'))
    $recovered = [WinMonNative]::Strips([uint32]$process.Id)
    if ($recovered.Count -ne 1 -or
        [WinMonNative]::GetProp($recovered[0], $probe) -ne [IntPtr]::Zero -or
        -not [WinMonNative]::IsWindowVisible($recovered[0])) {
        throw 'Shell recovery did not recreate a usable strip'
    }

    Assert-FloatingPosition
    $network = Open-Submenu 'Monitored Network'
    $restored = [WinMonNative]::NetworkChoice($network, 1, $true)
    if ($restored -ne $selected) {
        throw 'Shell recovery changed the selected network'
    }
    [WinMonNative]::ClickMenuLabel($network, 'All')
    Wait-MenuClosed

    $submenu = Open-Submenu 'Taskbar Display Position'
    [WinMonNative]::ClickMenuLabel($submenu, 'Left')
    Wait-Until {
        (Get-ItemPropertyValue 'HKCU:\Software\Win Mon' 'TaskbarDisplayPosition') -eq 1
    } 'Left choice did not persist' | Out-Null
    Wait-MenuClosed
    Exit-WinMon
    $process.Dispose()
    $process = $null
    Start-WinMon
    Assert-FloatingPosition
    if ((Get-ItemPropertyValue 'HKCU:\Software\Win Mon' 'TaskbarDisplayPosition') -ne 1) {
        throw 'Restart lost the position preference'
    }
    $strip = [WinMonNative]::Strips([uint32]$process.Id)[0]
    if ([WinMonNative]::IsWindowVisible($strip)) {
        $bounds = [WinMonNative+Rect]::new()
        $taskbar = [WinMonNative+Rect]::new()
        $taskbarWindow = [WinMonNative]::FindWindow('Shell_TrayWnd', $null)
        if (-not [WinMonNative]::GetWindowRect($strip, [ref]$bounds) -or
            -not [WinMonNative]::GetWindowRect($taskbarWindow, [ref]$taskbar)) {
            throw 'Placement geometry missing'
        }
        $offset = [Math]::Round(4 * [WinMonNative]::GetDpiForWindow($taskbarWindow) / 96)
        if ($bounds.left -ne $taskbar.left + $offset) {
            throw 'Restored Left placement is wrong'
        }
    }
    else {
        Write-Output 'Left region unavailable. See the separate Left input and occupancy test.'
    }
    Exit-WinMon
    Write-Output 'Application lifecycle, network selection and display restoration passed.'
}
catch {
    if ($process) {
        Write-Host "Acceptance process $($process.Id), exited=$($process.HasExited)"
        Write-Host ([WinMonNative]::DescribeWindows([uint32]$process.Id))
    }
    if ($duplicate) {
        Write-Host "Second instance $($duplicate.Id), exited=$($duplicate.HasExited)"
        if ($duplicate.HasExited) {
            Write-Host "Second instance exit code: $($duplicate.ExitCode)"
        }
        else {
            Write-Host ([WinMonNative]::DescribeWindows([uint32]$duplicate.Id))
        }
    }
    throw
}
finally {
    try {
        [WinMonNative]::RestoreCursor()
        foreach ($owned in @($duplicate, $process)) {
            if ($owned -and -not $owned.HasExited) {
                Stop-Process -Id $owned.Id -Force
                $owned.WaitForExit(5000) | Out-Null
            }
            if ($owned) {
                $owned.Dispose()
            }
        }
    }
    finally {
        $key = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($keyPath)
        try {
            foreach ($name in $names) {
                if ($before.ContainsKey($name)) {
                    $key.SetValue($name, $before[$name].Value, $before[$name].Kind)
                }
                else {
                    $key.DeleteValue($name, $false)
                }
            }
            $empty = $key.ValueCount -eq 0 -and $key.SubKeyCount -eq 0
        } finally {
            $key.Dispose()
        }
        if (-not $keyExisted -and $empty) {
            [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey($keyPath, $false)
        }
    }
}
