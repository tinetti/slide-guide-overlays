# Uninstalls Slide Guide Overlays (installed by setup.ps1). Run from Add/Remove Programs, from
# the install folder it lives in.
#
# As the user it asks for confirmation and waits for iRacing and the app to be closed, then runs
# itself again elevated (-Elevated) to unregister the VR layer and remove the shortcuts, the
# Add/Remove Programs entry and the install folder. Settings in %APPDATA%\SlideGuideOverlays and
# laps in %LOCALAPPDATA%\SlideGuideOverlays\laps are removed only if the user says yes; the window's
# browser data beside the laps always is.

param([switch]$Elevated)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms

$AppName      = 'Slide Guide Overlays'
$Dest         = $PSScriptRoot
$PsExe        = Join-Path $env:windir 'System32\WindowsPowerShell\v1.0\powershell.exe'
$UninstallKey = 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\SlideGuideOverlays'
$LayerKeys    = 'HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit', 'HKCU:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit'
$Shortcuts    = (Join-Path ([Environment]::GetFolderPath('CommonPrograms')) "$AppName.lnk"),
                (Join-Path ([Environment]::GetFolderPath('CommonDesktopDirectory')) "$AppName.lnk")
$SettingsDir  = Join-Path $env:APPDATA 'SlideGuideOverlays'
$BrowserDir   = Join-Path $env:LOCALAPPDATA 'SlideGuideOverlays'  # WebView2 data and laps

# Don't keep the install folder busy as our working directory
[Environment]::CurrentDirectory = $env:TEMP

$owner = New-Object System.Windows.Forms.Form -Property @{ TopMost = $true; ShowInTaskbar = $false }
function Show-Msg([string]$text, [string]$buttons = 'OK', [string]$icon = 'Information') {
    return [System.Windows.Forms.MessageBox]::Show($owner, $text, "Uninstall $AppName", $buttons, $icon).ToString()
}

function Wait-Closed([string]$processName, [string]$what, [string]$why, [string]$how = 'Close it') {
    while (Get-Process -Name $processName -ErrorAction SilentlyContinue) {
        if ((Show-Msg "$what is running. $why`n`n$how, then click Retry." 'RetryCancel' 'Warning') -ne 'Retry') { exit 1 }
    }
}

# ---- Elevated stage ----------------------------------------------------------------------------
if ($Elevated) {
    try {
        foreach ($key in $LayerKeys) {
            if (-not (Test-Path $key)) { continue }
            (Get-Item $key).Property | Where-Object { $_ -like '*XR_APILAYER_slideguide_overlay.json' } |
                ForEach-Object { Remove-ItemProperty -Path $key -Name $_ }
        }
        foreach ($path in $Shortcuts) { Remove-Item -Path $path -Force -ErrorAction SilentlyContinue }
        Remove-Item -Path $UninstallKey -Recurse -Force -ErrorAction SilentlyContinue

        # This script lives in the folder, so delete it from a separate (elevated) process once
        # we've exited
        Start-Process -FilePath (Join-Path $env:windir 'System32\cmd.exe') -WindowStyle Hidden -WorkingDirectory $env:TEMP `
            -ArgumentList "/c ping -n 3 127.0.0.1 >nul & rmdir /s /q `"$Dest`""
        exit 0
    }
    catch {
        Show-Msg "Uninstall failed:`n`n$($_.Exception.Message)" 'OK' 'Error' | Out-Null
        exit 1
    }
}

# ---- User stage --------------------------------------------------------------------------------
try {
    if ((Show-Msg "Remove $AppName?`n`nThis deletes $Dest and unregisters the VR layer. Windows will ask for administrator rights." 'YesNo' 'Question') -ne 'Yes') { exit 1 }

    Wait-Closed 'iRacingSim*' 'iRacing' 'It keeps the VR layer file locked while it runs.'
    Wait-Closed 'slide-guide-overlays' $AppName 'Its files can''t be removed while it runs.' 'Right-click the Slide Guide icon near the clock and choose Exit'

    try {
        $p = Start-Process -FilePath $PsExe -Verb RunAs -Wait -PassThru -WindowStyle Hidden `
            -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-WindowStyle', 'Hidden', '-File', "`"$PSCommandPath`"", '-Elevated'
    } catch {
        Show-Msg "$AppName was not removed: administrator rights are needed." 'OK' 'Warning' | Out-Null
        exit 1
    }
    if ($p.ExitCode -ne 0) { exit 1 }

    $msg = "$AppName has been removed."
    $kept = @($SettingsDir, (Join-Path $BrowserDir 'laps') | Where-Object { Test-Path $_ })
    if ($kept) {
        if ((Show-Msg "$msg`n`nAlso delete your settings and saved laps?`n$($kept -join "`n")" 'YesNo' 'Question') -eq 'Yes') {
            Remove-Item -Path $SettingsDir, $BrowserDir -Recurse -Force -ErrorAction SilentlyContinue
        } else {
            Remove-Item -Path (Join-Path $BrowserDir 'WebView2'), (Join-Path $BrowserDir 'update') -Recurse -Force -ErrorAction SilentlyContinue
        }
    } else {
        Remove-Item -Path $BrowserDir -Recurse -Force -ErrorAction SilentlyContinue
        Show-Msg $msg | Out-Null
    }
}
catch {
    Show-Msg "Uninstall failed:`n`n$($_.Exception.Message)" 'OK' 'Error' | Out-Null
    exit 1
}
