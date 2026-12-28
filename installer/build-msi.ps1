# Builds x64\SlideGuideOverlays.msi from the already-built binaries in x64\<Configuration>, with WiX 5.0.2
# (the last one without a maintenance fee), which it gets from nuget.org into x64\wix the first time.
# The package is the same for everyone and holds no team key.
# A dev build is refused, because such an app never looks for updates. -AllowDev is for trying things out.

param(
    [string]$Configuration = 'Release',
    [switch]$AllowDev
)

$ErrorActionPreference = 'Stop'

$root   = Split-Path $PSScriptRoot -Parent
$bin    = Join-Path $root "x64\$Configuration"
$tools  = Join-Path $root 'x64\wix'
$work   = Join-Path $root 'x64\installer'
$target = Join-Path $root 'x64\SlideGuideOverlays.msi'
$wixVersion = '5.0.2'

# Windows Installer allows at most 255.255.65535, so 2026.12.27.1 becomes 26.12.27001
function ConvertTo-MsiVersion([string]$version) {
    if ($version -ceq 'dev') { return '0.0.1' }
    if ($version -notmatch '\A20(\d\d)\.(\d{1,2})\.(\d{1,2})(?:\.(\d{1,3}))?\z') { throw "Not a version: $version" }
    return '{0}.{1}.{2}' -f [int]$Matches[1], [int]$Matches[2], ([int]$Matches[3] * 1000 + [int]$Matches[4])
}

$exe = Join-Path $bin 'slide-guide-overlays.exe'
if (-not (Test-Path $exe)) { throw "Missing $exe. Build the solution ($Configuration|x64) first." }
$version = "$((Get-Item $exe).VersionInfo.ProductVersion)".Trim()
if (-not $version) { throw "$exe has no version. Build the solution again." }
if ($version -ceq 'dev' -and -not $AllowDev) {
    throw "$exe is a dev build, which never updates. Build with /p:AppVersion=<version>, or pass -AllowDev."
}
$msiVersion = ConvertTo-MsiVersion $version

# Only fails by exit code: with 'Stop', PowerShell 5.1 would also stop at a warning on stderr
function Invoke-Tool([string]$file, [string[]]$arguments) {
    $ErrorActionPreference = 'Continue'
    & $file @arguments 2>&1 | ForEach-Object { Write-Host "$_" }
    if ($LASTEXITCODE -ne 0) { throw "$(Split-Path $file -Leaf) $($arguments[0]) failed (exit code $LASTEXITCODE)." }
}

New-Item -ItemType Directory -Force -Path $work | Out-Null
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'
$env:DOTNET_NOLOGO = '1'
$wix = Join-Path $tools 'wix.exe'
if (-not (Test-Path $wix)) { Invoke-Tool 'dotnet' @('tool', 'install', 'wix', '--version', $wixVersion, '--tool-path', $tools) }

# The license page wants RTF
$rtf = Join-Path $work 'license.rtf'
$text = [IO.File]::ReadAllText((Join-Path $root 'LICENSE')) -replace '([\\{}])', '\$1' -replace '\r?\n', "\par`r`n"
[IO.File]::WriteAllText($rtf, "{\rtf1\ansi\deff0{\fonttbl{\f0 Segoe UI;}}\fs18 $text}", [Text.Encoding]::ASCII)

if (Test-Path $target) { Remove-Item $target -Force }
Push-Location $work  # WiX keeps its extensions in the current folder
try {
    Invoke-Tool $wix @('extension', 'add', "WixToolset.UI.wixext/$wixVersion")
    Invoke-Tool $wix @('build', (Join-Path $PSScriptRoot 'package.wxs'), '-arch', 'x64', '-ext', 'WixToolset.UI.wixext', '-pdbtype', 'none',
        '-d', "AppVersion=$version", '-d', "MsiVersion=$msiVersion", '-d', "Bin=$bin", '-d', "Root=$root", '-d', "License=$rtf", '-o', $target)
    # ICE57 thinks the shortcuts are per user, but the package only installs for all users. ICE61 warns that
    # it also replaces the same version, which is on purpose.
    Invoke-Tool $wix @('msi', 'validate', '-sice', 'ICE57', '-sice', 'ICE61', $target)
}
finally { Pop-Location }

Write-Host "Built $target"
Write-Host "Version $version ($msiVersion)"
