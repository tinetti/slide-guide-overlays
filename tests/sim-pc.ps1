# Windows side of tests/sim-pc.sh, which copies this script and slide-guide-ci.tgz (the working
# tree) to the user's home folder. Every command syncs and builds first, so a stale exe can't pass.
param(
    [Parameter(Mandatory = $true)][ValidateSet('build', 'unit', 'side', 'installer', 'scan', 'package', 'smoke')][string]$Command,
    [string]$Case = '',  # smoke cases, with + between them. tests/sim-pc.sh checks the names.
    [string]$Version = '',
    [switch]$ForceFail,
    [int]$LimitSeconds = 0  # for all smoke cases together, without the build; 0 = none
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
        $vrActions = @(& $query 'SELECT `Action`, `Type`, `Source`, `Target` FROM `CustomAction`' 4)
        $sequence = @{}
        & $query 'SELECT `Action`, `Sequence`, `Condition` FROM `InstallExecuteSequence`' 3 | ForEach-Object { $a = $_.Split('|', 3); $sequence[$a[0]] = $a }
        $removed = @()
        if (@(& $query 'SELECT `Name` FROM `_Tables`' 1) -ccontains 'RemoveFile') {
            $removed = @(& $query 'SELECT `FileName`, `DirProperty`, `InstallMode` FROM `RemoveFile`' 3 | ForEach-Object { $_.Split('|')[-3..-1] -join '|' })
        }
    }
    finally {
        # Else the file stays open
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($db)
        [void][Runtime.InteropServices.Marshal]::FinalReleaseComObject($installer)
        [GC]::Collect(); [GC]::WaitForPendingFinalizers()
    }
    if ($props -cnotcontains "ARPCOMMENTS|Version $version") { throw "The MSI does not say that it is version $version." }
    # A changed upgrade code would install next to the old version instead of replacing it
    foreach ($p in "ProductVersion|$msiVersion", 'UpgradeCode|{6F0B7C55-2F0D-4B0E-9C39-5D1B1C7E4A92}', 'ALLUSERS|1', 'MSIRESTARTMANAGERCONTROL|Disable') {
        if ($props -cnotcontains $p) { throw "The MSI does not have the property $p." }
    }
    # Scripts run by an installer are what antivirus programs look for
    if ($actions -match 'powershell|cmd(\.exe)?\s|\.ps1|\.vbs') { throw "The MSI runs a script: $actions" }

    # Uninstalling must take the VR layer out of the registry, as the system (3154), while the exe is still there. An
    # update must not.
    $remove = $sequence['RemoveVrLayer']
    if ($vrActions -cnotcontains 'RemoveVrLayer|3154|AppExe|--remove-vr-layer' -or -not $remove -or
        $remove[2] -cne 'REMOVE="ALL" AND NOT UPGRADINGPRODUCTCODE' -or
        [int]$remove[1] -le [int]$sequence['InstallInitialize'][1] -or [int]$remove[1] -ge [int]$sequence['RemoveFiles'][1]) {
        throw 'Uninstalling the MSI does not remove the VR layer from the registry.'
    }
    # 2 is on uninstall
    if ($removed -cnotcontains 'slide-guide-xr-layer.dll.old*|INSTALLFOLDER|2') { throw "Uninstalling the MSI leaves old copies of the VR layer: $($removed -join ', ')" }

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
    foreach ($v in @(@('2020.1.2', '20.1.2000'), @('2020.1.2.34', '20.1.2034'))) {
        Invoke-Build $v[0]
        Assert-ExeVersion $v[0] $(if ($v[0].Split('.').Count -eq 3) { "$($v[0]).0" } else { $v[0] }) $v[0]
        Test-Msi $v[0] $v[1]
    }

    # An incremental build must notice that the version is gone
    Invoke-Build
    Assert-ExeVersion 'dev' '0.0.0.0' '2020.1.2.34'
    Write-Host 'Version OK: 2020.1.2, 2020.1.2.34, then dev'

    $refused = $false
    try { & (Join-Path $Root 'installer\build-msi.ps1') } catch { $refused = "$_" -match '-AllowDev' }
    if (-not $refused) { throw 'build-msi.ps1 packages a dev build without -AllowDev.' }
    Test-Msi 'dev' '0.0.1'
}

function Test-Unit {
    & (Join-Path $Bin 'telemetry-tests.exe')
    if ($LASTEXITCODE -ne 0) { throw 'Unit tests failed.' }
}

# How often the app has the side of the reference right, on real recordings. iRacing writes true positions only there.
function Test-Side {
    $folder = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'iRacing\telemetry'
    & (Join-Path $Bin 'telemetry-tests.exe') --side (Join-Path $Root 'testdata\side_recordings.txt') $folder
    if ($LASTEXITCODE -ne 0) { throw 'The side of the reference is not right often enough.' }
}

# Only reports: a finding must fail the check, not disappear
function Invoke-DefenderScan([string]$file) {
    $scanner = Join-Path $env:ProgramFiles 'Windows Defender\MpCmdRun.exe'
    if (-not (Test-Path $scanner)) { throw "Can't scan $file`: no $scanner." }
    & $scanner -Scan -ScanType 3 -File $file -DisableRemediation
    if ($LASTEXITCODE -ne 0) { throw "The Defender scan of $file failed or found something (exit code $LASTEXITCODE)." }
}

# A dev build, so not the same files as in a release
function Test-Scan {
    & (Join-Path $Root 'installer\build-msi.ps1') -AllowDev
    Invoke-DefenderScan (Join-Path $Root 'x64\SlideGuideOverlays.msi')
    foreach ($f in 'slide-guide-overlays.exe', 'slide-guide-xr-layer.dll') { Invoke-DefenderScan (Join-Path $Bin $f) }
}

# Packages the binaries just built, without tests. tests/sim-pc.sh reads the SHA-256.
function Invoke-Package {
    & (Join-Path $Root 'installer\build-msi.ps1')
    Write-Host "SHA-256: $((Get-FileHash (Join-Path $Root 'x64\SlideGuideOverlays.msi')).Hash)"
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
        while (-not (Test-Path $result) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 50 }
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
    'side'      { Test-Side }
    'installer' { Test-Installer }
    'scan'      { Test-Scan }
    'package'   { Invoke-Package }
    'smoke' {
        $failed = @()
        $total = [Diagnostics.Stopwatch]::StartNew()
        foreach ($c in $Case.Split('+')) {
            $clock = [Diagnostics.Stopwatch]::StartNew()
            $how = 'PASS'
            try { Invoke-Smoke $c } catch { Write-Host "FAIL: $_"; $how = 'FAIL'; $failed += $c }
            Write-Host "== $how $c ($([Math]::Round($clock.Elapsed.TotalSeconds)) s)"
        }
        $took = [int][Math]::Ceiling($total.Elapsed.TotalSeconds)
        Write-Host "== TOTAL $took s$(if ($LimitSeconds) { ", limit $LimitSeconds s" })"
        $why = @()
        if ($failed) { $why += "smoke $failed" }
        if ($LimitSeconds -and $took -gt $LimitSeconds) {
            Write-Host "== OVER LIMIT: $took s, limit $LimitSeconds s"
            $why += "the smoke cases took $took s, over the limit of $LimitSeconds s"
        }
        if ($why) { throw ($why -join ', and ') }
    }
}
Write-Host "PASS: $Command $Case$Version"
exit 0
