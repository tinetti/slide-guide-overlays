# Windows side of tests/sim-pc.sh, which copies this script and slide-guide-ci.tgz (the working
# tree) to the user's home folder. Every command syncs and builds first, so a stale exe can't pass.
param(
    [Parameter(Mandatory = $true)][ValidateSet('build', 'unit', 'installer', 'package', 'smoke')][string]$Command,
    [string]$Case = '',  # smoke cases, with + between them. tests/sim-pc.sh checks the names.
    [string]$Version = '',
    [switch]$ForceFail
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
trap { Write-Host "FAIL: $_"; exit 1 }

$Root    = Join-Path $env:USERPROFILE 'slide-guide-ci'
$Bin     = Join-Path $Root 'x64\Release'
$MsBuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe'

function Assert-DesktopFree {
    $me = "$env:COMPUTERNAME\$env:USERNAME"
    # Covers Remote Desktop too, unlike Win32_ComputerSystem.UserName. With no session quser writes to
    # stderr, which is fatal under Stop.
    $sessions = @(& { $ErrorActionPreference = 'Continue'; quser $env:USERNAME 2>$null } | Select-Object -Skip 1)
    if (-not ($sessions -match '\sActive\s')) {
        if ($sessions -match '\sDisc\s') { throw "Remote Desktop is disconnected for $me. Reconnect it, or log in at the Sim PC, then try again." }
        throw "$me is not logged in at the Sim PC's desktop. The smoke tests need that session."
    }
    if (Get-Process -Name 'iRacingSim*') { throw 'iRacing is running on the Sim PC. Close it, then try again.' }
    if (Get-Process -Name 'slide-guide-overlays*') { throw 'Slide Guide Overlays is already running on the Sim PC. Exit it, then try again.' }
}

# Only changed files are written, stamped with this PC's clock, so incremental builds see exactly
# what changed even if the two clocks disagree.
function Sync-Tree {
    $new = Join-Path $env:TEMP 'slide-guide-ci-new'
    if (Test-Path $new) { Remove-Item $new -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $new, $Root | Out-Null
    & "$env:windir\System32\tar.exe" -xzf (Join-Path $env:USERPROFILE 'slide-guide-ci.tgz') -C $new
    if ($LASTEXITCODE -ne 0) { throw 'Could not extract the source archive.' }

    $keep = @{}
    foreach ($f in Get-ChildItem $new -Recurse -File -Force) {
        $rel = $f.FullName.Substring($new.Length + 1)
        $keep[$rel] = $true
        $dest = Join-Path $Root $rel
        if ((Test-Path -LiteralPath $dest) -and
            (Get-FileHash -LiteralPath $dest).Hash -eq (Get-FileHash -LiteralPath $f.FullName).Hash) { continue }
        New-Item -ItemType Directory -Force -Path (Split-Path $dest) | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination $dest -Force
        (Get-Item -LiteralPath $dest -Force).LastWriteTime = Get-Date
    }
    foreach ($f in Get-ChildItem $Root -Recurse -File -Force) {
        $rel = $f.FullName.Substring($Root.Length + 1)
        # x64\ (here and in the project folders) is build output
        if (-not $keep[$rel] -and $rel -notmatch '(^|\\)(x64|\.vs)\\') { Remove-Item -LiteralPath $f.FullName -Force }
    }
    Remove-Item $new -Recurse -Force
}

# Without a version it is a dev build
function Invoke-Build([string]$version) {
    $extra = @(if ($version) { "/p:AppVersion=$version" })
    # Without node reuse: Windows ends the kept processes with the SSH session, maybe during the next build
    & $MsBuild (Join-Path $Root 'slide-guide-overlays.sln') /p:Configuration=Release /p:Platform=x64 /m /nodeReuse:false /nologo /v:minimal @extra
    if ($LASTEXITCODE -ne 0) { throw "Build failed (exit code $LASTEXITCODE)." }
}

# String values assigned to a variable in a script, without running it
function Get-AssignedStrings([string]$script, [string]$name) {
    $errors = $null
    $ast = [System.Management.Automation.Language.Parser]::ParseFile($script, [ref]$null, [ref]$errors)
    if ($errors) { throw "$script does not parse: $($errors[0])" }
    $assign = $ast.Find({ param($n) $n -is [System.Management.Automation.Language.AssignmentStatementAst] -and "$($n.Left)" -eq "`$$name" }, $true)
    if (-not $assign) { throw "No `$$name in $script" }
    $assign.Right.FindAll({ param($n) $n -is [System.Management.Automation.Language.StringConstantExpressionAst] }, $true) | ForEach-Object { $_.Value }
}

# setup.ps1's functions that find, check and save the team key, without running setup
function Test-TeamKey {
    $setup = Join-Path $Root 'installer\setup.ps1'
    $ast = [System.Management.Automation.Language.Parser]::ParseFile($setup, [ref]$null, [ref]$null)
    foreach ($name in 'Read-Settings', 'Get-KeyState', 'Get-ActiveConfig', 'ConvertTo-TeamKey', 'Save-TeamKey') {
        $fn = $ast.Find({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $name }, $true)
        if (-not $fn) { throw "No $name in setup.ps1" }
        . ([scriptblock]::Create($fn.Extent.Text))
    }

    $key  = '0123456789abcdef' * 4  # made up
    $utf8 = New-Object Text.UTF8Encoding($false)
    $dir  = Join-Path $env:TEMP ('slide-guide-key-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $dir | Out-Null
    try {
        $file = Join-Path $dir 'config.json'
        $old  = Join-Path $dir 'old.json'

        if ((Get-KeyState $file) -cne 'missing') { throw 'No config: the key is not missing.' }
        $states = @(
            @('', 'missing'), @('{}', 'missing'), @('{"General":{"team_key":""}}', 'missing'), @('{"General":{"team_name":"x"}}', 'missing'),
            @('{"General":{"team_key":"old"}}', 'present'),
            @('{"General":', 'unreadable'), @('[1]', 'unreadable'), @('[{}]', 'unreadable'), @('{"General":[]}', 'unreadable'), @('{"General":null}', 'unreadable')
        )
        foreach ($case in $states) {
            $json, $expected = $case
            [IO.File]::WriteAllText($file, $json, $utf8)
            $state = Get-KeyState $file
            if ($state -cne $expected) { throw "Key state of '$json' is '$state', not '$expected'." }
        }

        Remove-Item $file
        if ((Get-ActiveConfig $file $old) -ne $file) { throw 'Without any config, the new one is not used.' }
        [IO.File]::WriteAllText($old, '{"General":{"team_key":"old"}}', $utf8)
        if ((Get-ActiveConfig $file $old) -ne $old) { throw 'A config that is not migrated yet is not used.' }
        if ((Get-KeyState (Get-ActiveConfig $file $old)) -cne 'present') { throw 'The key in a config that is not migrated yet is not found.' }
        [IO.File]::WriteAllText($file, '{}', $utf8)
        if ((Get-ActiveConfig $file $old) -ne $file) { throw 'The old config is used although there is a new one.' }

        foreach ($text in "  $key`r`n", "`n$key", $key.ToUpper()) {
            if ((ConvertTo-TeamKey $text) -cne $text.Trim()) { throw 'A valid key is rejected or changed.' }
        }
        foreach ($text in '', '   ', $key.Substring(1), "${key}0", ($key.Substring(1) + 'g'), ($key.Substring(0, 32) + ' ' + $key.Substring(32))) {
            if ((ConvertTo-TeamKey $text) -cne '') { throw "An invalid key of $($text.Length) characters is accepted." }
        }

        $fresh = Join-Path $dir 'new folder\config.json'
        Save-TeamKey $fresh $key
        if ([IO.File]::ReadAllBytes($fresh)[0] -ne [byte][char]'{') { throw 'The new config does not start with {.' }
        if (([IO.File]::ReadAllText($fresh) | ConvertFrom-Json).General.team_key -cne $key) { throw 'The key is not in the new config.' }

        $json = '{"General":{"team_key":"old"}}'
        [IO.File]::WriteAllText($file, $json, $utf8)
        Save-TeamKey $file $key
        if ([IO.File]::ReadAllText($file) -cne $json) { throw 'A config that has a key was changed.' }

        $json = '{"General":'
        [IO.File]::WriteAllText($file, $json, $utf8)
        $threw = $false
        try { Save-TeamKey $file $key } catch { $threw = $true }
        if (-not $threw) { throw 'Saving to a damaged config did not fail.' }
        if ([IO.File]::ReadAllText($file) -cne $json) { throw 'A damaged config was changed.' }

        $name = 'J' + [char]0xF6 + 'rg'
        $json = '{"General":{"team_name":"' + $name + '","relay_port":1234,"team_key":""},"OverlaySlipAngleFrontRear":{"scroll_speed":0.35},' +
                '"Layout":{"stacks":[{"top":0,"panels":[{"id":1,"graph":"slip","who":"me"}]}]}}'
        [IO.File]::WriteAllText($file, $json, $utf8)
        Save-TeamKey $file $key
        $text = [IO.File]::ReadAllText($file)
        $cfg = $text | ConvertFrom-Json
        if ($cfg.General.team_key -cne $key) { throw 'The key is not in the existing config.' }
        if ($cfg.General.team_name -cne $name -or $cfg.General.relay_port -ne 1234 -or $cfg.OverlaySlipAngleFrontRear.scroll_speed -ne 0.35) { throw 'Saving the key changed another setting.' }
        if ($text -notmatch '"stacks":\s*\[\s*\{' -or $text -notmatch '"panels":\s*\[\s*\{' -or $cfg.Layout.stacks[0].panels[0].graph -cne 'slip') { throw 'Saving the key changed the layout.' }
    }
    finally { Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue }
    Write-Host 'Team key OK'
}

# The real key dialog, with keys and clicks in place of showing it. SSH sessions have their own
# clipboard, so John's isn't touched.
function Test-KeyDialog {
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $ast = [System.Management.Automation.Language.Parser]::ParseFile((Join-Path $Root 'installer\setup.ps1'), [ref]$null, [ref]$null)
    foreach ($name in 'ConvertTo-TeamKey', 'Read-TeamKey') {
        $fn = $ast.Find({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $name }, $true)
        $text = $fn.Extent.Text
        if ($name -eq 'Read-TeamKey') {
            if (-not $text.Contains('[void]$form.ShowDialog()')) { throw 'Read-TeamKey does not show its dialog as expected.' }
            $text = $text.Replace('[void]$form.ShowDialog()', '. $UseDialog')
        }
        . ([scriptblock]::Create($text))
    }
    function Invoke-Event($control, [string]$method, $e) {
        $m = [System.Windows.Forms.Control].GetMethod($method, [Reflection.BindingFlags]'Instance, NonPublic')
        [void]$m.Invoke($control, [object[]]@($e.PSObject.BaseObject))
    }

    $AppName = 'Test'
    $key = '0123456789abcdef' * 4  # made up
    foreach ($text in $key, "`r`n$key", "  $key `r`n") {
        foreach ($how in 'Control, V', 'Shift, Insert', 'menu') {
            [System.Windows.Forms.Clipboard]::SetText($text)
            $UseDialog = {
                [void]$box.Handle
                if ($how -eq 'menu') {
                    if ($box.ContextMenuStrip) { $box.ContextMenuStrip.Items[0].PerformClick() } else { $box.Paste() }
                } else {
                    $e = New-Object System.Windows.Forms.KeyEventArgs ([System.Windows.Forms.Keys]$how)
                    Invoke-Event $box 'OnKeyDown' $e
                    if (-not $e.SuppressKeyPress) { $box.Paste() }  # what Windows does with the key
                }
                if ((ConvertTo-TeamKey $box.Text) -cne $key) { throw "Pasting the key with '$how' put $($box.Text.Length) characters in the box." }
                Invoke-Event $ok 'OnClick' ([EventArgs]::Empty)
            }
            if ((Read-TeamKey) -cne $key) { throw 'Continue does not return the key.' }
        }
    }
    $UseDialog = { $box.Text = $key; Invoke-Event $skip 'OnClick' ([EventArgs]::Empty) }
    if ((Read-TeamKey) -cne '') { throw 'Skip returns a key.' }
    [System.Windows.Forms.Clipboard]::Clear()
    Write-Host 'Key dialog OK'
}

# Functions of setup.ps1 as text
function Get-SetupFunctions([string[]]$names) {
    $ast = [System.Management.Automation.Language.Parser]::ParseFile((Join-Path $Root 'installer\setup.ps1'), [ref]$null, [ref]$null)
    foreach ($name in $names) {
        $fn = $ast.Find({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $name }, $true)
        if (-not $fn) { throw "No $name in setup.ps1" }
        $fn.Extent.Text
    }
}

# setup.ps1 replaces all files or none, in a scratch folder
function Test-InstallFiles {
    . ([scriptblock]::Create((Get-SetupFunctions 'Install-Files')))
    $dir  = Join-Path $env:TEMP ('slide-guide-files-' + [Guid]::NewGuid().ToString('N'))
    $src  = Join-Path $dir 'src'
    $dest = Join-Path $dir 'new folder\app [1]'  # with characters that are wildcards
    $names = 'a.exe', 'b.dll', 'c.txt'
    function Set-Files([string]$folder, [string]$text) {
        [void][IO.Directory]::CreateDirectory($folder)
        foreach ($n in $names) { [IO.File]::WriteAllText((Join-Path $folder $n), "$text $n") }
    }
    function Assert-Files([string]$want, [string]$what) {
        $got = @([IO.Directory]::GetFiles($dest) | Sort-Object | ForEach-Object { "$(Split-Path $_ -Leaf)=$([IO.File]::ReadAllText($_))" }) -join '|'
        if ($got -cne $want) { throw "Install-Files, $what`: the folder has '$got', not '$want'." }
    }
    function Assert-Throws([string]$file, [string]$what) {
        $message = ''
        try { Install-Files $src $dest $names } catch { $message = $_.Exception.Message }
        if ($message -notlike "$file could not be replaced. ?*") { throw "Install-Files, $what`: it says '$message'." }
        if ($message -like '*could not be put back*') { throw "Install-Files, $what`: '$message'" }
    }
    $old = 'a.exe=old a.exe|b.dll=old b.dll|c.txt=old c.txt'
    $new = 'a.exe=new a.exe|b.dll=new b.dll|c.txt=new c.txt'
    try {
        Set-Files $src 'new'
        Install-Files $src $dest $names
        Assert-Files $new 'fresh folder'

        Set-Files $dest 'old'
        Install-Files $src $dest $names
        Assert-Files $new 'all replaced'

        # Each of them in use, the last one too: that is after the others were replaced
        foreach ($n in $names) {
            Set-Files $dest 'old'
            $lock = [IO.File]::Open((Join-Path $dest $n), 'Open', 'Read', 'Read')
            try { Assert-Throws $n "$n in use" } finally { $lock.Dispose() }
            Assert-Files $old "$n in use"
        }
        Install-Files $src $dest $names
        Assert-Files $new 'again after a failure'

        # A new file that wasn't there before is gone again
        Set-Files $dest 'old'
        [IO.File]::Delete((Join-Path $dest 'a.exe'))
        $lock = [IO.File]::Open((Join-Path $dest 'c.txt'), 'Open', 'Read', 'Read')
        try { Assert-Throws 'c.txt' 'a file is new' } finally { $lock.Dispose() }
        Assert-Files 'b.dll=old b.dll|c.txt=old c.txt' 'a file is new'

        Set-Files $dest 'old'
        [IO.File]::Delete((Join-Path $src 'b.dll'))
        Assert-Throws 'b.dll' 'one missing in the package'
        Assert-Files $old 'one missing in the package'

        # Left by an install that was cut off, or while something still used the old file
        Set-Files $src 'new'
        foreach ($rest in 'a.exe.old', 'c.txt.old', 'b.dll.new') { [IO.File]::WriteAllText((Join-Path $dest $rest), 'rest') }
        Install-Files $src $dest $names
        Assert-Files $new 'leftovers'
        Set-Files $dest 'old'
        [IO.File]::WriteAllText((Join-Path $dest 'c.txt.old'), 'rest')
        $lock = [IO.File]::Open((Join-Path $dest 'c.txt.old'), 'Open', 'Read', 'Read')
        try { Assert-Throws 'c.txt' 'a leftover in use' } finally { $lock.Dispose() }
        Assert-Files "$old|c.txt.old=rest" 'a leftover in use'
    }
    finally { Remove-Item -LiteralPath $dir -Recurse -Force -ErrorAction SilentlyContinue }
    Write-Host 'Replacing files OK'
}

# Both stages of setup.ps1 as they are in the script, each in a process of its own, with functions in place of
# everything that asks, starts or waits, and scratch folders and registry keys in place of the real ones
function Test-SetupStages {
    $ast = [System.Management.Automation.Language.Parser]::ParseFile((Join-Path $Root 'installer\setup.ps1'), [ref]$null, [ref]$null)
    $userStage = @($ast.EndBlock.Statements | Where-Object { $_ -is [System.Management.Automation.Language.TryStatementAst] })
    $elevatedStage = @($ast.EndBlock.Statements | Where-Object { $_ -is [System.Management.Automation.Language.IfStatementAst] -and "$($_.Clauses[0].Item1)" -ceq '$Elevated' })
    if ($userStage.Count -ne 1 -or $elevatedStage.Count -ne 1) { throw 'setup.ps1 does not have its two stages.' }

    $id  = 'slide-guide-setup-' + [Guid]::NewGuid().ToString('N')
    $dir = Join-Path $env:TEMP $id
    $key = "HKCU:\Software\$id"
    $common = @'
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 1  # a variable that isn't replaced here must not be used
$AppName = 'Test'; $Version = '1'; $PsExe = 'powershell'; $slept = 0
$Src = "$dir\src"; $Dest = "$dir\app"; $Exe = "$Dest\app.exe"; $Manifest = "$Dest\layer.json"; $Files = 'app.exe', 'install-vr-layer.ps1'
$StartMenuLnk = "$dir\menu.lnk"; $DesktopLnk = "$dir\desktop.lnk"; $SettingsDir = "$dir\settings"
$OldDest = "$dir\old"; $OldUninstallKey = "$key\old"; $OldShortcuts = "$dir\old1.lnk", "$dir\old2.lnk"
$UninstallKey = "$key\uninstall"; $LayerKey = "$key\layers"
Add-Type -AssemblyName System.Drawing
function Log([string]$text) { [IO.File]::AppendAllText("$dir\log.txt", "$text|") }
function Show-Msg([string]$text, [string]$buttons = 'OK', [string]$icon = 'Information') { Log "$icon after $slept ms"; return 'Cancel' }
function Show-Dialog { Log 'dialog'; return @{ Button = $answer; Checked = $true } }
function Read-TeamKey { Log 'key'; return '' }
function New-Shortcut([string]$path) { Log (Split-Path $path -Leaf) }
function Start-Sleep([int]$Milliseconds) { $script:slept += $Milliseconds }
function Get-Process([string]$Name) {
    if ($Name -like 'iRacing*') { return $sim }
    if ($app -gt 0) { $script:app--; return 1 }
}
function Start-Process([string]$FilePath, [string]$Verb, [switch]$Wait, [switch]$PassThru, [string]$WindowStyle, $ArgumentList) {
    if ($Verb -ne 'RunAs') { Log "start $(Split-Path "$ArgumentList".Trim('"') -Leaf)"; return }
    Log "elevate$(($ArgumentList | Select-Object -Skip 7) -join '')"
    if ($declined) { throw 'canceled by the user' }
    return @{ ExitCode = $elevatedExit }
}
$sim = $null; $app = 0; $declined = $false; $elevatedExit = 0; $answer = ''
'@
    # Returns what was logged and the exit code
    function Invoke-Stage([string]$setUp, [string]$functions, [string]$stage) {
        $script = Join-Path $dir 'stage.ps1'
        [IO.File]::WriteAllText((Join-Path $dir 'log.txt'), '')
        [IO.File]::WriteAllText($script, "`$dir = '$dir'; `$key = '$key'`r`n$common`r`n$functions`r`n$setUp`r`n$stage")
        $out = & "$env:windir\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File $script *>&1
        return "$([IO.File]::ReadAllText((Join-Path $dir 'log.txt')))$LASTEXITCODE$(if ($out) { " $out" })"
    }
    function Assert-Stage([string]$got, [string]$want, [string]$what) {
        if ($got -cne $want) { throw "setup.ps1, $what`: '$got', not '$want'." }
    }
    try {
        foreach ($d in 'src', 'app', 'settings') { New-Item -ItemType Directory -Path (Join-Path $dir $d) | Out-Null }
        foreach ($f in 'app\app.exe', 'menu.lnk') { [IO.File]::WriteAllText((Join-Path $dir $f), 'old') }

        # The user stage. Without a team key, which only a normal install may ask for.
        $config = Join-Path $dir 'settings\config.json'
        [IO.File]::WriteAllText($config, '{"General":{}}')
        $functions = (Get-SetupFunctions 'Wait-Closed', 'Read-Settings', 'Get-KeyState', 'Get-ActiveConfig', 'Save-TeamKey', 'Start-App') -join "`r`n"
        foreach ($case in @(
            @('', 'elevate-Elevated-Update|start menu.lnk|0', 'update'),
            @('$app = 8', 'elevate-Elevated-Update|start menu.lnk|0', 'update, the app takes 2 s to exit'),
            @('$app = 1000', 'Warning after 20000 ms|start menu.lnk|1', 'update, the app stays open and Cancel'),
            @('$sim = 1', 'Warning after 0 ms|start menu.lnk|1', 'update, iRacing is running and Cancel'),
            @('$declined = $true', 'elevate-Elevated-Update|start menu.lnk|1', 'update, the prompt is declined'),
            @('$elevatedExit = 1', 'elevate-Elevated-Update|start menu.lnk|1', 'update, the elevated stage failed'),
            @('function Wait-Closed { throw "x" }', 'Error after 0 ms|start menu.lnk|1', 'update, an error'),
            @('Remove-Item $StartMenuLnk', 'elevate-Elevated-Update|start app.exe|0', 'update without the Start menu shortcut'),
            @('[IO.File]::WriteAllText($DesktopLnk, "x")', 'elevate-Elevated-DesktopShortcut-Update|start app.exe|0', 'update with a desktop shortcut'),
            @('Remove-Item $Exe', 'elevate-Elevated-DesktopShortcut-Update|0', 'update, the exe is missing')
        )) {
            $setUp, $want, $what = $case
            Assert-Stage (Invoke-Stage "`$Update = `$true; $setUp" $functions $userStage[0].Extent.Text) $want $what
            if ([IO.File]::ReadAllText($config) -cne '{"General":{}}') { throw "setup.ps1, $what`: config.json was changed." }
        }
        [IO.File]::WriteAllText((Join-Path $dir 'app\app.exe'), 'old')
        foreach ($case in @(
            @('$answer = "Cancel"', 'dialog|1', 'install, Cancel'),
            @('$answer = "Install"', 'dialog|key|elevate-Elevated-DesktopShortcut|dialog|0', 'install'),
            @('$answer = "Install"; $declined = $true', 'dialog|key|elevate-Elevated-DesktopShortcut|Warning after 0 ms|1', 'install, the prompt is declined'),
            @('$answer = "Install"; $app = 1', 'dialog|key|Warning after 0 ms|1', 'install, the app is running and Cancel')
        )) {
            $setUp, $want, $what = $case
            Assert-Stage (Invoke-Stage "`$Update = `$false; $setUp" $functions $userStage[0].Extent.Text) $want $what
        }

        # The elevated stage, in the scratch folder. Its layer script only says that it ran.
        [IO.File]::WriteAllText((Join-Path $dir 'src\app.exe'), 'new')
        [IO.File]::WriteAllText((Join-Path $dir 'src\install-vr-layer.ps1'), 'Log "layer script"')
        $functions = (Get-SetupFunctions 'Install-Files', 'Test-LayerEnabled') -join "`r`n"
        . ([scriptblock]::Create((Get-SetupFunctions 'Test-LayerEnabled')))
        $layers = "$key\layers"; $manifest = Join-Path $dir 'app\layer.json'
        if (Test-LayerEnabled $layers $manifest) { throw 'Test-LayerEnabled is true without the key.' }
        New-Item -Path $layers -Force | Out-Null
        New-ItemProperty -Path $layers -Name 'C:\other\layer.json' -PropertyType DWord -Value 0 | Out-Null
        foreach ($case in @(@('none', $null, $false), @('DWord', 0, $true), @('DWord', 1, $false), @('String', '0', $false), @('QWord', 0, $false))) {
            $type, $value, $on = $case
            Remove-ItemProperty -Path $layers -Name $manifest -ErrorAction SilentlyContinue
            if ($type -ne 'none') { New-ItemProperty -Path $layers -Name $manifest -PropertyType $type -Value $value | Out-Null }
            if ((Test-LayerEnabled $layers $manifest) -ne $on) { throw "Test-LayerEnabled with $type $value is not $on." }
            foreach ($update in $true, $false) {
                [IO.File]::WriteAllText((Join-Path $dir 'app\app.exe'), 'old')
                $got = Invoke-Stage "`$Elevated = `$true; `$DesktopShortcut = `$false; `$Update = `$$update" $functions $elevatedStage[0].Extent.Text
                Assert-Stage $got "menu.lnk|$(if ($on -or -not $update) { 'layer script|' })0" "elevated, update $update, layer value $type $value"
                if ([IO.File]::ReadAllText((Join-Path $dir 'app\app.exe')) -cne 'new') { throw 'The elevated stage did not replace the file.' }
            }
        }
        [IO.File]::WriteAllText((Join-Path $dir 'app\app.exe'), 'old')
        Remove-Item (Join-Path $dir 'src\install-vr-layer.ps1')
        $got = Invoke-Stage '$Elevated = $true; $DesktopShortcut = $false; $Update = $true' $functions $elevatedStage[0].Extent.Text
        Assert-Stage $got 'Error after 0 ms|1' 'elevated, a file is missing'
        if ([IO.File]::ReadAllText((Join-Path $dir 'app\app.exe')) -cne 'old') { throw 'A failed update changed a file.' }
    }
    finally {
        Remove-Item $dir -Recurse -Force -ErrorAction SilentlyContinue
        Remove-Item $key -Recurse -Force -ErrorAction SilentlyContinue
    }
    Write-Host 'Setup stages OK'
}

# The version is in the exe's code and in its resources. $inCode is the version to look for in the
# code: $want itself, or for a dev build one that must be gone.
function Assert-ExeVersion([string]$want, [string]$numbers, [string]$inCode) {
    $exe = Join-Path $Bin 'slide-guide-overlays.exe'
    $info = (Get-Item $exe).VersionInfo
    $found = "$($info.ProductVersion) $($info.ProductMajorPart).$($info.ProductMinorPart).$($info.ProductBuildPart).$($info.ProductPrivatePart)"
    if ($found -cne "$want $numbers") { throw "The exe's version is '$found', not '$want $numbers'." }
    # As appVersion() returns it: resources are UTF-16
    $code = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($exe)).Contains("`0$inCode`0")
    if ($code -ne ($want -ceq $inCode)) { throw "The exe's code has another version than '$want'." }
}

function Test-Setup {
    Test-TeamKey
    Test-KeyDialog
    Test-InstallFiles
    Test-SetupStages
    Get-AssignedStrings (Join-Path $Root 'installer\uninstall.ps1') 'AppName' | Out-Null  # parses
}

# Packages the binaries that Invoke-Build built with this version, and checks the package
function Test-Package([string]$version) {
    $numbers = if ($version.Split('.').Count -eq 3) { "$version.0" } else { $version }
    Assert-ExeVersion $version $numbers $version
    $build = Join-Path $Root 'installer\build-installer.ps1'
    foreach ($p in 'TeamKeyFile', 'ConfigFile') {
        if ((Get-Command $build).Parameters.ContainsKey($p)) { throw "build-installer.ps1 has -$p`: the package must be the same for everyone, without a key." }
    }
    & $build
    # Else Windows takes it for an installer, because of its name, and the app can't start it (error 740)
    $package = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes((Join-Path $Root 'x64\SlideGuideOverlaysSetup.exe')))
    if ($package -notmatch '<requestedExecutionLevel\s+level="asInvoker"') { throw 'The package does not say that it runs without administrator rights.' }
    $packaged = (Get-Content -Raw (Join-Path $Root 'x64\installer\stage\version.txt')).Trim()
    if ($packaged -cne $version) { throw "version.txt says '$packaged', not '$version'." }
    $installed = @(Get-AssignedStrings (Join-Path $Root 'installer\setup.ps1') 'Files')
    $staged = @(Get-ChildItem (Join-Path $Root 'x64\installer\stage') -File | ForEach-Object { $_.Name })
    if ($staged -notcontains 'WebView2Loader.dll') { throw 'The package does not contain WebView2Loader.dll.' }
    # The package is public: nothing else may be in it, such as a key or settings
    $own = 'setup.ps1', 'setup.cmd', 'version.txt'
    foreach ($f in $staged) {
        if ($own + $installed -notcontains $f) { throw "$f is packaged, but setup.ps1 does not install it." }
    }
    foreach ($f in $own + $installed) {
        if ($staged -notcontains $f) { throw "$f is not packaged." }
    }
    Write-Host "Package OK: $($staged -join ', ')"
}

# Opens the package that build-msi.ps1 makes of the binaries just built. Installs nothing.
function Test-Msi([string]$version, [string]$msiVersion) {
    & (Join-Path $Root 'installer\build-msi.ps1') -AllowDev:($version -ceq 'dev')
    $msi = Join-Path $Root 'x64\SlideGuideOverlays.msi'

    $installer = New-Object -ComObject WindowsInstaller.Installer
    $db = $installer.OpenDatabase($msi, 0)
    $query = {
        param([string]$sql, [int]$columns)
        $view = $db.OpenView($sql)
        [void]$view.Execute()
        while ($r = $view.Fetch()) { (1..$columns | ForEach-Object { $r.StringData($_) }) -join '|' }
        [void]$view.Close()
    }
    try {
        $props = @(& $query 'SELECT `Property`, `Value` FROM `Property`' 2)
        $actions = @(& $query 'SELECT `Action`, `Target` FROM `CustomAction`' 2)
        $names = @(& $query 'SELECT `FileName` FROM `File`' 1 | ForEach-Object { $_.Split('|')[-1] })
    }
    finally {
        # Else the file stays open
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($db)
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($installer)
        [GC]::Collect(); [GC]::WaitForPendingFinalizers()
    }
    # A changed upgrade code would install next to the old version instead of replacing it
    foreach ($p in "ProductVersion|$msiVersion", 'UpgradeCode|{6F0B7C55-2F0D-4B0E-9C39-5D1B1C7E4A92}', 'ALLUSERS|1', 'MSIRESTARTMANAGERCONTROL|Disable') {
        if ($props -cnotcontains $p) { throw "The MSI does not have the property $p." }
    }
    # Scripts run by an installer are what antivirus programs look for
    if ($actions -match 'powershell|cmd(\.exe)?\s|\.ps1|\.vbs') { throw "The MSI runs a script: $actions" }

    # The package is public: nothing else may be in it, such as a key or settings
    $want = @{
        'slide-guide-overlays.exe'            = "$Bin\slide-guide-overlays.exe"
        'WebView2Loader.dll'                  = "$Root\webview2\WebView2Loader.dll"
        'slide-guide-xr-layer.dll'            = "$Bin\slide-guide-xr-layer.dll"
        'XR_APILAYER_slideguide_overlay.json' = "$Root\xr_layer\XR_APILAYER_slideguide_overlay.json"
        'README.txt'                          = "$Root\installer\README.txt"
    }
    if (Compare-Object @($want.Keys) $names) { throw "The MSI has other files than expected: $($names -join ', ')" }
    $out = Join-Path $env:TEMP ('slide-guide-msi-' + [Guid]::NewGuid().ToString('N'))
    try {
        $p = Start-Process "$env:windir\System32\msiexec.exe" -ArgumentList '/a', "`"$msi`"", '/qn', "TARGETDIR=`"$out`"" -Wait -PassThru
        if ($p.ExitCode -ne 0) { throw "The MSI could not be extracted (exit code $($p.ExitCode))." }
        foreach ($f in $want.Keys) {
            $found = @(Get-ChildItem $out -Recurse -File -Filter $f)
            if ($found.Count -ne 1 -or (Get-FileHash $found[0].FullName).Hash -ne (Get-FileHash $want[$f]).Hash) { throw "$f in the MSI is not the one that was built." }
        }
    }
    finally { Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue }
    Write-Host "MSI OK: $msiVersion, $($names -join ', ')"
}

function Test-Installer {
    $testVersion = '2020.1.2'
    Invoke-Build $testVersion
    Test-Setup
    Test-Package $testVersion
    Test-Msi $testVersion '20.1.2000'

    # An incremental build must notice that the version is gone
    Invoke-Build
    Assert-ExeVersion 'dev' '0.0.0.0' $testVersion
    Write-Host "Version OK: $testVersion, then dev"

    $build = Join-Path $Root 'installer\build-installer.ps1'
    $refused = $false
    try { & $build } catch { $refused = "$_" -match '-AllowDev' }
    if (-not $refused) { throw 'build-installer.ps1 packages a dev build without -AllowDev.' }
    & $build -AllowDev

    $refused = $false
    try { & (Join-Path $Root 'installer\build-msi.ps1') } catch { $refused = "$_" -match '-AllowDev' }
    if (-not $refused) { throw 'build-msi.ps1 packages a dev build without -AllowDev.' }
    Test-Msi 'dev' '0.0.1'
}

function Test-Unit {
    & (Join-Path $Bin 'telemetry-tests.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Unit tests failed.' }
}

# Only reports: a finding must stop the release, not disappear
function Invoke-DefenderScan([string]$file) {
    $scanner = Join-Path $env:ProgramFiles 'Windows Defender\MpCmdRun.exe'
    if (-not (Test-Path $scanner)) { throw "Can't scan the package: no $scanner." }
    & $scanner -Scan -ScanType 3 -File $file -DisableRemediation
    if ($LASTEXITCODE -ne 0) { throw "The Defender scan of the package failed or found something (exit code $LASTEXITCODE)." }
}

# Tests the binaries just built and packages those same ones. tests/sim-pc.sh reads the SHA-256.
function Invoke-Package {
    # What was just built. The Mac compares the other files with the commit.
    $built = @{}
    foreach ($f in 'slide-guide-overlays.exe', 'slide-guide-xr-layer.dll') { $built[$f] = (Get-FileHash (Join-Path $Bin $f)).Hash }
    Test-Unit
    Test-Setup
    Test-Package $Version
    foreach ($f in $built.Keys) {
        if ((Get-FileHash (Join-Path $Root "x64\installer\stage\$f")).Hash -ne $built[$f]) { throw "$f changed during the tests. Is another run using the Sim PC?" }
    }
    $package = Join-Path $Root 'x64\SlideGuideOverlaysSetup.exe'
    $hash = (Get-FileHash $package).Hash
    Invoke-DefenderScan $package
    if ((Get-FileHash $package).Hash -ne $hash) { throw 'The package changed during the scan. Is another run using the Sim PC?' }
    Write-Host "SHA-256: $hash"
}

# SSH processes run outside the desktop session, so the UI test runs there as a scheduled task
function Invoke-Smoke([string]$Case) {
    Assert-DesktopFree
    $run = Join-Path $env:TEMP ('slide-guide-smoke-' + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $run | Out-Null
    $result = Join-Path $run 'result.txt'
    $log    = Join-Path $run 'log.txt'
    $task   = Split-Path $run -Leaf
    $psArgs = "-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File `"$Root\tests\smoke.ps1`" -Case $Case -Exe `"$Bin\slide-guide-overlays.exe`" -RunDir `"$run`""
    if ($ForceFail) { $psArgs += ' -ForceFail' }
    try {
        Register-ScheduledTask -TaskName $task `
            -Action (New-ScheduledTaskAction -Execute 'powershell.exe' -Argument $psArgs) `
            -Principal (New-ScheduledTaskPrincipal -UserId "$env:COMPUTERNAME\$env:USERNAME" -LogonType Interactive -RunLevel Limited) `
            -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries) | Out-Null
        Start-ScheduledTask -TaskName $task
        $deadline = (Get-Date).AddSeconds(120)
        while (-not (Test-Path $result) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 250 }
        if (Test-Path $log) { Get-Content $log | ForEach-Object { Write-Host $_ } }
        if (-not (Test-Path $result)) { throw "smoke $Case wrote no result within 120 s." }
        $r = (Get-Content -Raw $result).Trim()
        if ($r -ne 'PASS') { throw "smoke $Case" }
    }
    finally {
        Stop-ScheduledTask -TaskName $task -ErrorAction SilentlyContinue
        Unregister-ScheduledTask -TaskName $task -Confirm:$false -ErrorAction SilentlyContinue
        # Left over only if smoke.ps1 was cut off. Ids are the copies it started, from our build folder.
        $pids = Join-Path $run 'pids.txt'
        if (Test-Path $pids) {
            foreach ($id in Get-Content $pids) {
                Get-Process -Id $id -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq "$Bin\slide-guide-overlays.exe" } | Stop-Process -Force
            }
        }
        Remove-Item $run -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($Command -eq 'smoke') {
    if (-not $Case) { throw 'smoke needs a case.' }
    Assert-DesktopFree
}
if (($Command -eq 'package') -ne [bool]$Version) { throw 'package needs a version, and only package takes one.' }
Sync-Tree
Invoke-Build $Version
switch ($Command) {
    'unit'      { Test-Unit }
    'installer' { Test-Installer }
    'package'   { Invoke-Package }
    'smoke' {
        $failed = @()
        foreach ($c in $Case.Split('+')) {
            $clock = [Diagnostics.Stopwatch]::StartNew()
            $how = 'PASS'
            try { Invoke-Smoke $c } catch { Write-Host "FAIL: $_"; $how = 'FAIL'; $failed += $c }
            Write-Host "== $how $c ($([Math]::Round($clock.Elapsed.TotalSeconds)) s)"
        }
        if ($failed) { throw "smoke $failed" }
    }
}
Write-Host "PASS: $Command $Case$Version"
exit 0
