# Builds x64\SlideGuideOverlaysSetup.exe, a self-extracting installer, with IExpress (part of
# Windows, nothing to download). It packages the already-built binaries from x64\<Configuration>
# and does not build the solution: build that first.
#
# The package extracts to a temp folder and runs setup.cmd -> setup.ps1, which does the actual
# install (see setup.ps1). The exe is unsigned, so SmartScreen will warn about an unknown publisher.

param(
    [string]$Configuration = 'Release',
    # Optional file holding the 64-hex-char team relay key; setup.ps1 writes it to General.team_key.
    # Anyone with the resulting installer can read the key and join the relay.
    [string]$TeamKeyFile,
    # Optional partial config.json (sections -> keys) for one person, e.g. installer\users\austin.json.
    # setup.ps1 writes its values over the user's config, except a name that is already set. Output becomes SlideGuideOverlaysSetup-<name>.exe.
    [string]$ConfigFile
)

$ErrorActionPreference = 'Stop'

$root   = Split-Path $PSScriptRoot -Parent
$bin    = Join-Path $root "x64\$Configuration"
$work   = Join-Path $root 'x64\installer'
$stage  = Join-Path $work 'stage'
$sed    = Join-Path $work 'SlideGuideOverlaysSetup.sed'
$suffix = if ($ConfigFile) { '-' + [IO.Path]::GetFileNameWithoutExtension($ConfigFile) } else { '' }
$target = Join-Path $root "x64\SlideGuideOverlaysSetup$suffix.exe"

$binFiles = 'slide-guide-overlays.exe', 'WebView2Loader.dll', 'slide-guide-xr-layer.dll', 'XR_APILAYER_slideguide_overlay.json',
            'install-vr-layer.ps1', 'uninstall-vr-layer.ps1'
$ownFiles = 'setup.ps1', 'uninstall.ps1', 'README.txt'

foreach ($f in $binFiles) {
    if (-not (Test-Path (Join-Path $bin $f))) { throw "Missing $bin\$f. Build the solution ($Configuration|x64) first." }
}

# Stage everything in one folder
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage | Out-Null
foreach ($f in $binFiles) { Copy-Item (Join-Path $bin $f) $stage }
foreach ($f in $ownFiles) { Copy-Item (Join-Path $PSScriptRoot $f) $stage }
# cmd wants CRLF line endings, whatever git checked out
(Get-Content (Join-Path $PSScriptRoot 'setup.cmd')) -join "`r`n" | Set-Content -Path (Join-Path $stage 'setup.cmd') -Encoding Ascii

# Version shown in the installer and in Add/Remove Programs: date plus commit
$commit = 'nogit'
if ((Test-Path (Join-Path $root '.git')) -and (Get-Command git -ErrorAction SilentlyContinue)) {  # a source copy has no .git
    # Under 'Stop', Windows PowerShell 5.1 turns any git stderr line (such as a CRLF warning) into
    # a terminating error, even with 2>$null
    $ErrorActionPreference = 'Continue'
    $c = & git -C $root rev-parse --short HEAD 2>$null
    if ($LASTEXITCODE -eq 0 -and $c) {
        $commit = $c.Trim()
        & git -C $root diff --quiet HEAD 2>$null
        if ($LASTEXITCODE -ne 0) { $commit += '-modified' }
    }
    $ErrorActionPreference = 'Stop'
}
$version = "$(Get-Date -Format 'yyyy.MM.dd') ($commit)"
Set-Content -Path (Join-Path $stage 'version.txt') -Value $version -Encoding Ascii

if ($TeamKeyFile) {
    if (-not (Test-Path $TeamKeyFile)) { throw "Team key file not found: $TeamKeyFile" }
    if ((Get-Content -Raw -Path $TeamKeyFile).Trim() -notmatch '^[0-9a-fA-F]{64}$') {
        throw "Team key file $TeamKeyFile must hold exactly 64 hex characters (key not shown)."
    }
    # Written straight from file to file so the key never sits in a variable or the console
    Set-Content -Path (Join-Path $stage 'team_key.txt') -Value (Get-Content -Raw -Path $TeamKeyFile).Trim() -NoNewline -Encoding Ascii
}

if ($ConfigFile) {
    if (-not (Test-Path $ConfigFile)) { throw "Config file not found: $ConfigFile" }
    Get-Content -Raw -Path $ConfigFile | ConvertFrom-Json | Out-Null  # throws on invalid JSON
    Copy-Item -Path $ConfigFile -Destination (Join-Path $stage 'config_overrides.json')
}

# IExpress directive file
$files = Get-ChildItem $stage -File | Select-Object -ExpandProperty Name
$fileStrings = for ($i = 0; $i -lt $files.Count; $i++) { "FILE$i=`"$($files[$i])`"" }
$fileRefs    = for ($i = 0; $i -lt $files.Count; $i++) { "%FILE$i%=" }
$sedText = @"
[Version]
Class=IEXPRESS
SEDVersion=3
[Options]
PackagePurpose=InstallApp
ShowInstallProgramWindow=1
HideExtractAnimation=1
UseLongFileName=1
InsideCompressed=0
CAB_FixedSize=0
CAB_ResvCodeSigning=0
RebootMode=N
InstallPrompt=%InstallPrompt%
DisplayLicense=%DisplayLicense%
FinishMessage=%FinishMessage%
TargetName=%TargetName%
FriendlyName=%FriendlyName%
AppLaunched=%AppLaunched%
PostInstallCmd=%PostInstallCmd%
AdminQuietInstCmd=%AdminQuietInstCmd%
UserQuietInstCmd=%UserQuietInstCmd%
SourceFiles=SourceFiles
[Strings]
InstallPrompt=
DisplayLicense=
FinishMessage=
TargetName=$target
FriendlyName=Slide Guide Overlays Setup
AppLaunched=cmd /c setup.cmd
PostInstallCmd=<None>
AdminQuietInstCmd=
UserQuietInstCmd=
$($fileStrings -join "`r`n")
[SourceFiles]
SourceFiles0=$stage\
[SourceFiles0]
$($fileRefs -join "`r`n")
"@
Set-Content -Path $sed -Value $sedText -Encoding Ascii

if (Test-Path $target) { Remove-Item $target -Force }
# IExpress fails (exit code 1, no message under /Q) if the .sed path is quoted, so it can't
# contain spaces either
if ($sed -match ' ') { throw "IExpress can't take a path with spaces: $sed. Move the repo to a path without spaces." }
$p = Start-Process -FilePath (Join-Path $env:windir 'System32\iexpress.exe') -ArgumentList '/N', '/Q', $sed -Wait -PassThru
Remove-Item (Join-Path $stage 'team_key.txt') -Force -ErrorAction SilentlyContinue
if (-not (Test-Path $target)) { throw "IExpress did not produce $target (exit code $($p.ExitCode))." }

Write-Host "Built $target"
Write-Host "Version $version, $($files.Count) files: $($files -join ', ')"
