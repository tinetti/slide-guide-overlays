# Builds x64\SlideGuideOverlaysSetup.exe, a self-extracting installer, with IExpress (part of
# Windows, nothing to download). It packages the already-built binaries from x64\<Configuration>
# and does not build the solution: build that first.
#
# The package extracts to a temp folder and runs setup.cmd -> setup.ps1, which does the actual
# install (see setup.ps1). It is the same for everyone and holds no team key: setup asks for that.
# A dev build is refused, because such an app never looks for updates. -AllowDev is for trying things out.
# The exe is unsigned, so SmartScreen will warn about an unknown publisher.

param(
    [string]$Configuration = 'Release',
    [switch]$AllowDev
)

$ErrorActionPreference = 'Stop'

$root   = Split-Path $PSScriptRoot -Parent
$bin    = Join-Path $root "x64\$Configuration"
$work   = Join-Path $root 'x64\installer'
$stage  = Join-Path $work 'stage'
$sed    = Join-Path $work 'SlideGuideOverlaysSetup.sed'
$target = Join-Path $root "x64\SlideGuideOverlaysSetup.exe"

$binFiles = 'slide-guide-overlays.exe', 'WebView2Loader.dll', 'slide-guide-xr-layer.dll', 'XR_APILAYER_slideguide_overlay.json',
            'install-vr-layer.ps1', 'uninstall-vr-layer.ps1'
$ownFiles = 'setup.ps1', 'uninstall.ps1', 'README.txt'

foreach ($f in $binFiles) {
    if (-not (Test-Path (Join-Path $bin $f))) { throw "Missing $bin\$f. Build the solution ($Configuration|x64) first." }
}

# Version shown in the installer and in Add/Remove Programs: the one built into the exe
$version = "$((Get-Item (Join-Path $bin 'slide-guide-overlays.exe')).VersionInfo.ProductVersion)".Trim()
if (-not $version) { throw "$bin\slide-guide-overlays.exe has no version. Build the solution again." }
if ($version -ceq 'dev' -and -not $AllowDev) {
    throw "$bin\slide-guide-overlays.exe is a dev build, which never updates. Build with /p:AppVersion=<version>, or pass -AllowDev."
}

# Stage everything in one folder
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage | Out-Null
foreach ($f in $binFiles) { Copy-Item (Join-Path $bin $f) $stage }
foreach ($f in $ownFiles) { Copy-Item (Join-Path $PSScriptRoot $f) $stage }
# cmd wants CRLF line endings, whatever git checked out
(Get-Content (Join-Path $PSScriptRoot 'setup.cmd')) -join "`r`n" | Set-Content -Path (Join-Path $stage 'setup.cmd') -Encoding Ascii
Set-Content -Path (Join-Path $stage 'version.txt') -Value $version -Encoding Ascii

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
if (-not (Test-Path $target)) { throw "IExpress did not produce $target (exit code $($p.ExitCode))." }

Write-Host "Built $target"
Write-Host "Version $version, $($files.Count) files: $($files -join ', ')"
