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

# setup.ps1's rule for per-person settings, without running setup
function Test-Overrides {
    $ast = [System.Management.Automation.Language.Parser]::ParseFile((Join-Path $Root 'installer\setup.ps1'), [ref]$null, [ref]$null)
    $fn = $ast.Find({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Merge-Overrides' }, $true)
    if (-not $fn) { throw 'No Merge-Overrides in setup.ps1' }
    . ([scriptblock]::Create($fn.Extent.Text))

    $overrides = '{"General":{"team_name":"Pauly","relay_host":"new.example"}}'
    $cases = @(
        @('an empty config', '{}', 'Pauly'),
        @('an existing name', '{"General":{"team_name":"Mine","relay_host":"old.example"}}', 'Mine'),
        @('an empty name', '{"General":{"team_name":""}}', 'Pauly'),
        @('other settings', '{"General":{"relay_port":1234},"OverlaySlipAngleFrontRear":{"scroll_speed":0.5}}', 'Pauly')
    )
    foreach ($case in $cases) {
        $what, $json, $name = $case
        $cfg = $json | ConvertFrom-Json
        Merge-Overrides $cfg ($overrides | ConvertFrom-Json)
        if ($cfg.General.team_name -cne $name) { throw "Overrides with $what`: team_name is '$($cfg.General.team_name)', not '$name'." }
        if ($cfg.General.relay_host -cne 'new.example') { throw "Overrides with $what`: relay_host was not replaced." }
    }
    if ($cfg.OverlaySlipAngleFrontRear.scroll_speed -ne 0.5 -or $cfg.General.relay_port -ne 1234) { throw 'Overrides lost a setting they do not contain.' }
    Write-Host "Overrides OK: $($cases.Count) cases"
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
    Test-Overrides
    Get-AssignedStrings (Join-Path $Root 'installer\uninstall.ps1') 'AppName' | Out-Null  # parses
    & (Join-Path $Root 'installer\build-installer.ps1')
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
