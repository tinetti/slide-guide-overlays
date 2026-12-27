# Windows side of tests/sim-pc.sh, which copies this script and slide-guide-ci.tgz (the working
# tree) to the user's home folder. Every command syncs and builds first, so a stale exe can't pass.
param(
    [Parameter(Mandatory = $true)][ValidateSet('build', 'unit', 'installer', 'smoke')][string]$Command,
    [ValidateSet('', 'toggles', 'status', 'window', 'settings', 'move', 'stacks', 'graphs', 'lineup', 'menu', 'choices', 'reference', 'vrlayer', 'vrstacks', 'import', 'update')][string]$Case = '',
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
    & $MsBuild (Join-Path $Root 'slide-guide-overlays.sln') /p:Configuration=Release /p:Platform=x64 /m /nologo /v:minimal @extra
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

# The version is in the exe's code and in its resources
function Assert-ExeVersion([string]$want, [string]$numbers) {
    $exe = Join-Path $Bin 'slide-guide-overlays.exe'
    $info = (Get-Item $exe).VersionInfo
    $found = "$($info.ProductVersion) $($info.ProductMajorPart).$($info.ProductMinorPart).$($info.ProductBuildPart).$($info.ProductPrivatePart)"
    if ($found -cne "$want $numbers") { throw "The exe's version is '$found', not '$want $numbers'." }
    # As appVersion() returns it: resources are UTF-16
    $code = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($exe)).Contains("`0$TestVersion`0")
    if ($code -ne ($want -ceq $TestVersion)) { throw "The exe's code has another version than '$want'." }
}

function Test-Installer {
    $TestVersion = '2020.1.2'
    Invoke-Build $TestVersion
    Assert-ExeVersion $TestVersion '2020.1.2.0'
    Test-TeamKey
    Test-KeyDialog
    Get-AssignedStrings (Join-Path $Root 'installer\uninstall.ps1') 'AppName' | Out-Null  # parses
    $build = Join-Path $Root 'installer\build-installer.ps1'
    foreach ($p in 'TeamKeyFile', 'ConfigFile') {
        if ((Get-Command $build).Parameters.ContainsKey($p)) { throw "build-installer.ps1 has -$p`: the package must be the same for everyone, without a key." }
    }
    & $build
    $packaged = (Get-Content -Raw (Join-Path $Root 'x64\installer\stage\version.txt')).Trim()
    if ($packaged -cne $TestVersion) { throw "version.txt says '$packaged', not '$TestVersion'." }
    $installed = @(Get-AssignedStrings (Join-Path $Root 'installer\setup.ps1') 'Files')
    $staged = @(Get-ChildItem (Join-Path $Root 'x64\installer\stage') -File | ForEach-Object { $_.Name })
    if ($staged -notcontains 'WebView2Loader.dll') { throw 'The package does not contain WebView2Loader.dll.' }
    foreach ($f in $staged | Where-Object { $_ -notin 'setup.ps1', 'setup.cmd', 'version.txt' }) {
        if ($installed -notcontains $f) { throw "$f is packaged, but setup.ps1 does not install it." }
    }
    foreach ($f in $installed) {
        if ($staged -notcontains $f) { throw "setup.ps1 installs $f, but it is not packaged." }
    }
    Write-Host "Installer OK: $($installed -join ', ')"

    # An incremental build must notice that the version is gone
    Invoke-Build
    Assert-ExeVersion 'dev' '0.0.0.0'
    Write-Host "Version OK: $TestVersion, then dev"
}

# SSH processes run outside the desktop session, so the UI test runs there as a scheduled task
function Invoke-Smoke {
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
Sync-Tree
Invoke-Build
switch ($Command) {
    'unit' {
        & (Join-Path $Bin 'telemetry-tests.exe')
        if ($LASTEXITCODE -ne 0) { throw 'Unit tests failed.' }
    }
    'installer' { Test-Installer }
    'smoke'     { Invoke-Smoke }
}
Write-Host "PASS: $Command $Case"
exit 0
