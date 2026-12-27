# Installs Slide Guide Overlays for all users. Run by setup.cmd from the folder the
# self-extracting package (built by build-installer.ps1 with IExpress) was extracted to.
#
# Two stages:
# - As the user who started setup: asks for options (desktop shortcut) and, if config.json has
#   none yet, the team key, waits for iRacing and the app to be closed, then starts this script
#   again elevated (one UAC prompt).
# - Elevated (-Elevated): copies the app to Program Files\Slide Guide Overlays, creates the Start
#   menu shortcut (all users) and optionally a desktop shortcut (Public desktop), writes the
#   Add/Remove Programs entry (HKLM) and runs install-vr-layer.ps1 from the install folder to
#   register the OpenXR layer.
# - Back as the user: moves settings from an older per-user install (%LOCALAPPDATA%\Programs\
#   SlideGuideOverlays) to %APPDATA%\SlideGuideOverlays, saves the team key there and removes
#   that old install.
#
# The app keeps config.json in %APPDATA%\SlideGuideOverlays, because Program Files isn't writable
# (it falls back there whenever its working directory isn't writable). Re-running setup upgrades
# in place and keeps the settings.

param(
    [switch]$Elevated,
    [switch]$DesktopShortcut
)

$ErrorActionPreference = 'Stop'

$PsExe = Join-Path $env:windir 'System32\WindowsPowerShell\v1.0\powershell.exe'

# Make sure we're 64-bit PowerShell, or the registry writes land in WOW6432Node
if ([Environment]::Is64BitOperatingSystem -and -not [Environment]::Is64BitProcess) {
    $fwd = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-WindowStyle', 'Hidden', '-File', $PSCommandPath)
    if ($Elevated) { $fwd += '-Elevated' }
    if ($DesktopShortcut) { $fwd += '-DesktopShortcut' }
    & "$env:windir\Sysnative\WindowsPowerShell\v1.0\powershell.exe" @fwd
    exit $LASTEXITCODE
}

Add-Type -AssemblyName System.Windows.Forms, System.Drawing

$AppName      = 'Slide Guide Overlays'
$Src          = $PSScriptRoot
$Dest         = Join-Path ([Environment]::GetFolderPath('ProgramFiles')) $AppName
$Exe          = Join-Path $Dest 'slide-guide-overlays.exe'
$Manifest     = Join-Path $Dest 'XR_APILAYER_slideguide_overlay.json'
$UninstallKey = 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\SlideGuideOverlays'
$LayerKey     = 'HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit'
$Files        = 'slide-guide-overlays.exe', 'WebView2Loader.dll', 'slide-guide-xr-layer.dll', 'XR_APILAYER_slideguide_overlay.json',
                'install-vr-layer.ps1', 'uninstall-vr-layer.ps1', 'uninstall.ps1', 'README.txt'
$StartMenuLnk = Join-Path ([Environment]::GetFolderPath('CommonPrograms')) "$AppName.lnk"
$DesktopLnk   = Join-Path ([Environment]::GetFolderPath('CommonDesktopDirectory')) "$AppName.lnk"
$SettingsDir  = Join-Path $env:APPDATA 'SlideGuideOverlays'

# Older versions installed per user
$OldDest         = Join-Path $env:LOCALAPPDATA 'Programs\SlideGuideOverlays'
$OldUninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\SlideGuideOverlays'
$OldShortcuts    = (Join-Path ([Environment]::GetFolderPath('Programs')) "$AppName.lnk"),
                   (Join-Path ([Environment]::GetFolderPath('Desktop')) "$AppName.lnk")

$Version = 'dev'
$versionFile = Join-Path $Src 'version.txt'
if (Test-Path $versionFile) { $Version = (Get-Content $versionFile | Select-Object -First 1).Trim() }

# Message boxes need a topmost owner: this process has no visible window
$owner = New-Object System.Windows.Forms.Form -Property @{ TopMost = $true; ShowInTaskbar = $false }
function Show-Msg([string]$text, [string]$buttons = 'OK', [string]$icon = 'Information') {
    return [System.Windows.Forms.MessageBox]::Show($owner, $text, "$AppName Setup", $buttons, $icon).ToString()
}

# A dialog with an icon, a message, optional checkbox and buttons (rightmost first: each is
# @(tag, text)). The first button is the default, the last one is Cancel/Esc.
# Returns @{ Button = tag; Checked = bool }.
function Show-Dialog([string]$text, [System.Drawing.Icon]$icon, [object[]]$buttonDefs, [string]$checkText = '', [bool]$checked = $false) {
    $form = New-Object System.Windows.Forms.Form -Property @{
        Text = "$AppName Setup"; TopMost = $true; StartPosition = 'CenterScreen'
        FormBorderStyle = 'FixedDialog'; MaximizeBox = $false; MinimizeBox = $false
        AutoSize = $true; AutoSizeMode = 'GrowAndShrink'; Padding = New-Object System.Windows.Forms.Padding(12)
        Font = [System.Drawing.SystemFonts]::MessageBoxFont
    }
    $layout = New-Object System.Windows.Forms.TableLayoutPanel -Property @{ AutoSize = $true; ColumnCount = 2; RowCount = 3 }
    $pic = New-Object System.Windows.Forms.PictureBox -Property @{
        Image = $icon.ToBitmap(); SizeMode = 'AutoSize'; Margin = New-Object System.Windows.Forms.Padding(0, 0, 12, 0)
    }
    $label = New-Object System.Windows.Forms.Label -Property @{ Text = $text; AutoSize = $true; MaximumSize = New-Object System.Drawing.Size(460, 0) }
    $layout.Controls.Add($pic, 0, 0)
    $layout.Controls.Add($label, 1, 0)

    $check = $null
    if ($checkText) {
        $check = New-Object System.Windows.Forms.CheckBox -Property @{
            Text = $checkText; Checked = $checked; AutoSize = $true; Margin = New-Object System.Windows.Forms.Padding(0, 12, 0, 0)
        }
        $layout.Controls.Add($check, 1, 1)
    }

    $buttons = New-Object System.Windows.Forms.FlowLayoutPanel -Property @{
        AutoSize = $true; FlowDirection = 'RightToLeft'; Dock = 'Fill'; Margin = New-Object System.Windows.Forms.Padding(0, 16, 0, 0)
    }
    $form.Tag = $buttonDefs[-1][0]
    # RightToLeft: add the last (Cancel) button first so it ends up rightmost
    for ($i = $buttonDefs.Count - 1; $i -ge 0; $i--) {
        $b = $buttonDefs[$i]
        $btn = New-Object System.Windows.Forms.Button -Property @{ Text = $b[1]; Tag = $b[0]; AutoSize = $true; Padding = New-Object System.Windows.Forms.Padding(6, 2, 6, 2) }
        $btn.Add_Click({ param($s) $form.Tag = $s.Tag; $form.Close() })
        $buttons.Controls.Add($btn)
        if ($i -eq 0) { $form.AcceptButton = $btn }
        if ($i -eq $buttonDefs.Count - 1) { $form.CancelButton = $btn }
    }
    $layout.Controls.Add($buttons, 0, 2)
    $layout.SetColumnSpan($buttons, 2)
    $form.Controls.Add($layout)
    $form.Add_Shown({ $form.Activate() })
    [void]$form.ShowDialog()
    return @{ Button = [string]$form.Tag; Checked = ($check -and $check.Checked) }
}

function Wait-Closed([string]$processName, [string]$what, [string]$why, [string]$how = 'Close it') {
    while (Get-Process -Name $processName -ErrorAction SilentlyContinue) {
        if ((Show-Msg "$what is running. $why`n`n$how, then click Retry." 'RetryCancel' 'Warning') -ne 'Retry') { exit 1 }
    }
}

function New-Shortcut([string]$path) {
    $shell = New-Object -ComObject WScript.Shell
    $lnk = $shell.CreateShortcut($path)
    $lnk.TargetPath = $Exe
    $lnk.WorkingDirectory = $Dest
    $lnk.IconLocation = "$Exe,0"
    $lnk.Description = 'Front and rear slip angle overlay for iRacing'
    $lnk.Save()
}

# The team key in config.json. tests/sim-pc.ps1 loads and tests these five functions on their own.
# Never show the error of a failed read: ConvertFrom-Json puts the file's text, with the key, in it.

# The config as an object, empty if there is no file. Throws if it isn't a config.
function Read-Settings([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return New-Object PSObject }
    $text = [IO.File]::ReadAllText($path)
    if (-not $text.Trim()) { return New-Object PSObject }
    $cfg = ConvertFrom-Json $text
    # Not [PSCustomObject]: that is short for PSObject, which matches other types too
    if ($cfg -isnot [System.Management.Automation.PSCustomObject]) { throw 'config.json is not a JSON object.' }
    if ($cfg.PSObject.Properties['General'] -and $cfg.General -isnot [System.Management.Automation.PSCustomObject]) { throw 'General in config.json is not a JSON object.' }
    return $cfg
}

function Get-KeyState([string]$path) {
    try { $cfg = Read-Settings $path } catch { return 'unreadable' }
    if ("$($cfg.General.team_key)") { return 'present' }
    return 'missing'
}

# The config the app will use after this install: the old per-user one is only migrated if there is no new one
function Get-ActiveConfig([string]$new, [string]$old) {
    if (-not (Test-Path -LiteralPath $new) -and (Test-Path -LiteralPath $old)) { return $old }
    return $new
}

# The key without the spaces and line breaks around it, or '' if it isn't one
function ConvertTo-TeamKey([string]$text) {
    $text = $text.Trim()
    if ($text -match '\A[0-9a-fA-F]{64}\z') { return $text }
    return ''
}

# Never changes a key that is already there
function Save-TeamKey([string]$path, [string]$key) {
    $cfg = Read-Settings $path
    if ("$($cfg.General.team_key)") { return }
    if (-not $cfg.PSObject.Properties['General']) { $cfg | Add-Member -NotePropertyName General -NotePropertyValue (New-Object PSObject) }
    $cfg.General | Add-Member -NotePropertyName team_key -NotePropertyValue $key -Force
    New-Item -ItemType Directory -Force -Path (Split-Path $path) | Out-Null
    # UTF-8 without BOM: Set-Content -Encoding UTF8 in PowerShell 5.1 writes a BOM
    [IO.File]::WriteAllText($path, ($cfg | ConvertTo-Json -Depth 32), (New-Object Text.UTF8Encoding($false)))
}

# Asks for the team key until it is valid. Returns '' for Skip, Esc or closing the dialog.
function Read-TeamKey {
    $form = New-Object System.Windows.Forms.Form -Property @{
        Text = "$AppName Setup"; TopMost = $true; StartPosition = 'CenterScreen'
        FormBorderStyle = 'FixedDialog'; MaximizeBox = $false; MinimizeBox = $false
        AutoSize = $true; AutoSizeMode = 'GrowAndShrink'; Padding = New-Object System.Windows.Forms.Padding(12)
        Font = [System.Drawing.SystemFonts]::MessageBoxFont; Tag = ''
    }
    $layout = New-Object System.Windows.Forms.TableLayoutPanel -Property @{ AutoSize = $true; ColumnCount = 1; RowCount = 3 }
    $label = New-Object System.Windows.Forms.Label -Property @{
        Text = 'Paste the team key to share data with your teammates. You only need to do this once.'
        AutoSize = $true; MaximumSize = New-Object System.Drawing.Size(460, 0)
    }
    $box = New-Object System.Windows.Forms.TextBox -Property @{
        Width = 460; UseSystemPasswordChar = $true; AccessibleName = 'Team key'; Margin = New-Object System.Windows.Forms.Padding(3, 12, 3, 0)
    }
    # A text box stops pasting at the first line break, so with one before the key nothing would arrive
    $paste = { try { $box.Text = [System.Windows.Forms.Clipboard]::GetText().Trim() } catch { } }
    $box.Add_KeyDown({
        param($s, $e)
        if ("$($e.KeyData)" -in 'V, Control', 'Insert, Shift') { . $paste; $e.SuppressKeyPress = $true }
    })
    $menu = New-Object System.Windows.Forms.ContextMenuStrip
    [void]$menu.Items.Add('Paste', $null, $paste)
    $box.ContextMenuStrip = $menu
    $buttons = New-Object System.Windows.Forms.FlowLayoutPanel -Property @{
        AutoSize = $true; FlowDirection = 'RightToLeft'; Dock = 'Fill'; Margin = New-Object System.Windows.Forms.Padding(0, 16, 0, 0)
    }
    $pad  = New-Object System.Windows.Forms.Padding(6, 2, 6, 2)
    $skip = New-Object System.Windows.Forms.Button -Property @{ Text = 'Skip'; AutoSize = $true; Padding = $pad; TabIndex = 1 }
    $ok   = New-Object System.Windows.Forms.Button -Property @{ Text = 'Continue'; AutoSize = $true; Padding = $pad; TabIndex = 0 }
    $skip.Add_Click({ $form.Close() })
    $ok.Add_Click({
        $form.Tag = ConvertTo-TeamKey $box.Text
        if ($form.Tag) { $form.Close(); return }
        [void][System.Windows.Forms.MessageBox]::Show($form, "That isn't a team key. It has 64 characters, only 0-9 and a-f. Copy the whole key and paste it again.", $form.Text, 'OK', 'Warning')
        $box.SelectAll()
        [void]$box.Focus()
    })
    $buttons.Controls.Add($skip)  # RightToLeft: the first one is rightmost
    $buttons.Controls.Add($ok)
    $layout.Controls.Add($label, 0, 0)
    $layout.Controls.Add($box, 0, 1)
    $layout.Controls.Add($buttons, 0, 2)
    $form.Controls.Add($layout)
    $form.AcceptButton = $ok
    $form.CancelButton = $skip
    $form.Add_Shown({ $form.Activate(); [void]$box.Focus() })
    [void]$form.ShowDialog()
    return [string]$form.Tag
}

# ---- Elevated stage: everything machine-wide -------------------------------------------------
if ($Elevated) {
    try {
        New-Item -ItemType Directory -Force -Path $Dest | Out-Null
        foreach ($f in $Files) { Copy-Item -Path (Join-Path $Src $f) -Destination $Dest -Force }

        New-Shortcut $StartMenuLnk
        if ($DesktopShortcut) { New-Shortcut $DesktopLnk }
        else { Remove-Item -Path $DesktopLnk -Force -ErrorAction SilentlyContinue }

        # Add/Remove Programs entry
        $sizeKb = [int]((Get-ChildItem $Dest -File | Measure-Object Length -Sum).Sum / 1KB)
        New-Item -Path $UninstallKey -Force | Out-Null
        $strings = @{
            DisplayName     = $AppName
            DisplayVersion  = $Version
            Publisher       = 'slide-guide-overlays'
            InstallLocation = $Dest
            DisplayIcon     = "$Exe,0"
            UninstallString = "`"$PsExe`" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$Dest\uninstall.ps1`""
        }
        foreach ($k in $strings.Keys) { New-ItemProperty -Path $UninstallKey -Name $k -Value $strings[$k] -PropertyType String -Force | Out-Null }
        foreach ($k in 'NoModify', 'NoRepair') { New-ItemProperty -Path $UninstallKey -Name $k -Value 1 -PropertyType DWord -Force | Out-Null }
        New-ItemProperty -Path $UninstallKey -Name 'EstimatedSize' -Value $sizeKb -PropertyType DWord -Force | Out-Null

        # VR layer: the included script registers the manifest in the install folder and removes
        # registrations from other folders (e.g. an older per-user install)
        & (Join-Path $Dest 'install-vr-layer.ps1')
        exit 0
    }
    catch {
        Show-Msg "Setup failed:`n`n$($_.Exception.Message)" 'OK' 'Error' | Out-Null
        exit 1
    }
}

# ---- User stage ------------------------------------------------------------------------------
try {
    # Desktop shortcut: on by default, but an upgrade keeps whatever was chosen before
    if (Test-Path $Exe) { $wantDesktop = Test-Path $DesktopLnk }
    elseif (Test-Path $OldUninstallKey) { $wantDesktop = Test-Path $OldShortcuts[1] }
    else { $wantDesktop = $true }
    $intro = "Install $AppName $Version?`n`nFolder: $Dest`n`n" +
             'Windows will ask for administrator rights, to install to Program Files and register the VR overlay with OpenXR.'
    $r = Show-Dialog $intro ([System.Drawing.SystemIcons]::Question) @(@('Install', 'Install'), @('Cancel', 'Cancel')) 'Create a desktop shortcut' $wantDesktop
    if ($r.Button -ne 'Install') { exit 1 }

    # Ask for the team key only if there is none yet. An existing one is never changed.
    $oldConfig = Join-Path $OldDest 'config.json'
    $newConfig = Join-Path $SettingsDir 'config.json'
    $keyState = Get-KeyState (Get-ActiveConfig $newConfig $oldConfig)
    $teamKey = ''
    if ($keyState -eq 'missing') { $teamKey = Read-TeamKey }

    Wait-Closed 'iRacingSim*' 'iRacing' 'It keeps the VR layer file locked while it runs.'
    Wait-Closed 'slide-guide-overlays' $AppName 'Its files can''t be replaced while it runs.' 'Right-click the Slide Guide icon near the clock and choose Exit'

    $args2 = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-WindowStyle', 'Hidden', '-File', "`"$PSCommandPath`"", '-Elevated')
    if ($r.Checked) { $args2 += '-DesktopShortcut' }
    try {
        $p = Start-Process -FilePath $PsExe -Verb RunAs -Wait -PassThru -WindowStyle Hidden -ArgumentList $args2
    } catch {
        Show-Msg "$AppName was not installed: administrator rights are needed to install to Program Files." 'OK' 'Warning' | Out-Null
        exit 1
    }
    if ($p.ExitCode -ne 0) { exit 1 }  # the elevated stage already said why

    # Move settings from an older per-user install, then remove it (its VR layer registration
    # was already replaced by install-vr-layer.ps1)
    if ((Test-Path $oldConfig) -and -not (Test-Path $newConfig)) {
        New-Item -ItemType Directory -Force -Path $SettingsDir | Out-Null
        Copy-Item -Path $oldConfig -Destination $newConfig
    }

    if ($teamKey) {
        try { Save-TeamKey $newConfig $teamKey } catch { $keyState = 'unreadable' }
    }
    if (Test-Path $OldUninstallKey) {
        foreach ($path in $OldShortcuts) { Remove-Item -Path $path -Force -ErrorAction SilentlyContinue }
        Remove-Item -Path $OldUninstallKey -Recurse -Force -ErrorAction SilentlyContinue
        Remove-Item -Path $OldDest -Recurse -Force -ErrorAction SilentlyContinue
    }

    $layerOk = @((Get-Item $LayerKey -ErrorAction SilentlyContinue).Property) -contains $Manifest
    $where = 'the Start menu'
    if ($r.Checked) { $where += ' or the desktop shortcut' }
    $msg = "$AppName is installed in:`n$Dest`n`n" +
           "Start it from $where. Your settings (config.json) are saved in:`n$SettingsDir`n`n"
    if ($layerOk) {
        $msg += 'The VR overlay shows up the next time iRacing starts in OpenXR mode.'
    } else {
        $msg += 'The VR layer was not registered. To add it later, run install-vr-layer.ps1 in the install folder.'
    }
    if ($keyState -eq 'unreadable') {
        $msg += "`n`nYour settings file could not be read or changed, so setup left it alone. Repair or rename config.json before you start $AppName, which may overwrite it, then run this installer again."
    } elseif ($keyState -eq 'missing' -and -not $teamKey) {
        $msg += "`n`nTeam sharing is off. To turn it on, run this installer again and paste the team key."
    }
    $icon = if ($layerOk -and $keyState -ne 'unreadable') { [System.Drawing.SystemIcons]::Information } else { [System.Drawing.SystemIcons]::Warning }
    $f = Show-Dialog $msg $icon @(@('Start', "Start $AppName"), @('Folder', 'Open install folder'), @('Close', 'Close'))
    # Through Explorer, so the app starts un-elevated and as a normal desktop launch
    switch ($f.Button) {
        'Start'  { Start-Process -FilePath (Join-Path $env:windir 'explorer.exe') -ArgumentList "`"$StartMenuLnk`"" }
        'Folder' { Start-Process -FilePath (Join-Path $env:windir 'explorer.exe') -ArgumentList "`"$Dest`"" }
    }
}
catch {
    Show-Msg "Setup failed:`n`n$($_.Exception.Message)" 'OK' 'Error' | Out-Null
    exit 1
}
