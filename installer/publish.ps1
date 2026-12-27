# Builds a published version (Release|x64) and its installer, and uploads it over the existing
# SlideGuideOverlaysSetup.exe in Google Drive with rclone.
#
# rclone's copyto replaces the file's contents in place, so its Drive file ID (and therefore any
# share link) stays the same. The upload target is the SlideGuide folder, named by folder ID so a
# rename or a second folder with the same name can't redirect it.
#
# One-time setup:
#   winget install Rclone.Rclone
#   rclone config     -> new remote named "Google Drive" (or pass -Remote), storage "drive", scope 1 (full access: the
#                        narrower drive.file scope can't see a file rclone didn't create)
#   setx SLIDEGUIDE_DRIVE_FOLDER_ID <id>   the last part of the folder's Drive URL (or pass -FolderId). Not in
#                        this file because the repo is public. Open a new shell afterwards.
#
# The version must have been published with installer/release.sh, and its commit checked out. Otherwise the
# app would be offered an "update" to other code, or none at all.
#
# Usage:
#   installer\publish.ps1 -Version 2026.12.27              build, package, upload
#   installer\publish.ps1 -SkipBuild                       package and upload the binaries already in x64\Release
#   installer\publish.ps1 -Version 2026.12.27 -NoUpload    build and package only

param(
    [string]$Version = '',
    [switch]$SkipBuild,
    [switch]$NoUpload,
    [string]$Remote   = 'Google Drive',
    [string]$FolderId = $env:SLIDEGUIDE_DRIVE_FOLDER_ID,
    [string]$FileName = 'SlideGuideOverlaysSetup.exe'
)

$ErrorActionPreference = 'Stop'

$root  = Split-Path $PSScriptRoot -Parent
$setup = Join-Path $root 'x64\SlideGuideOverlaysSetup.exe'

function Find-Rclone {
    $cmd = Get-Command rclone -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    # winget installs put a link here, but PATH only picks it up in new shells
    $link = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Links\rclone.exe'
    if (Test-Path $link) { return $link }
    $pkg = Get-ChildItem (Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages') -Filter rclone.exe -Recurse -ErrorAction SilentlyContinue |
           Select-Object -First 1
    if ($pkg) { return $pkg.FullName }
    return $null
}

function Get-BuiltVersion {
    $exe = Join-Path $root 'x64\Release\slide-guide-overlays.exe'
    if (-not (Test-Path $exe)) { throw "Missing $exe. Leave out -SkipBuild to build it." }
    return "$((Get-Item $exe).VersionInfo.ProductVersion)".Trim()
}

function Assert-Published([string]$v) {
    # An annotated tag is listed twice. The second one, ending in ^{}, is the commit.
    $tag = @(git -C $root ls-remote --tags origin "refs/tags/v$v" "refs/tags/v$v^{}") | Select-Object -Last 1
    if ($LASTEXITCODE -ne 0) { throw "git could not read the tags of origin (exit code $LASTEXITCODE)." }
    if (-not $tag) { throw "Version $v is not published: origin has no tag v$v. Publish it with installer/release.sh first." }
    $commit = git -C $root rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw "git could not read the current commit (exit code $LASTEXITCODE)." }
    if (($tag -split '\s')[0] -ne $commit) { throw "The current commit is not version $v. Run 'git fetch --tags' and 'git checkout v$v' first." }
}

if ($SkipBuild) {
    $built = Get-BuiltVersion
    if ($Version -and $Version -cne $built) { throw "x64\Release has version $built, not $Version." }
    $Version = $built
}
elseif (-not $Version) { throw 'Which published version? Pass -Version, for example -Version 2026.12.27.' }
elseif (git -C $root status --porcelain) { throw 'There are changed or new files here, so this would not build the published version.' }
Assert-Published $Version

# Check rclone before spending time on a build
if (-not $NoUpload) {
    if (-not $FolderId) { throw "No Drive folder ID. Set SLIDEGUIDE_DRIVE_FOLDER_ID or pass -FolderId (see the top of this script)." }
    $rclone = Find-Rclone
    if (-not $rclone) { throw "rclone not found. Install it with 'winget install Rclone.Rclone', then run 'rclone config' (see the top of this script)." }
    $remotes = & $rclone listremotes
    if ($remotes -notcontains "${Remote}:") { throw "rclone has no remote named '$Remote'. Run 'rclone config' to add it (see the top of this script)." }
}

if (-not $SkipBuild) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw "vswhere.exe not found; is Visual Studio installed?" }
    $msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
    if (-not $msbuild) { throw "MSBuild not found." }

    Write-Host "Building Release|x64 with $msbuild"
    & $msbuild (Join-Path $root 'slide-guide-overlays.sln') /p:Configuration=Release /p:Platform=x64 "/p:AppVersion=$Version" /m /nologo /v:minimal
    if ($LASTEXITCODE -ne 0) { throw "Build failed (exit code $LASTEXITCODE)." }
}

& (Join-Path $PSScriptRoot 'build-installer.ps1') -Configuration Release

if ($NoUpload) { return }

$dest = "${Remote}:$FileName"
$flags = "--drive-root-folder-id=$FolderId"

$existing = & $rclone lsf $flags "${Remote}:" --files-only --include $FileName
if ($LASTEXITCODE -ne 0) { throw "rclone could not list the Drive folder (exit code $LASTEXITCODE)." }
if (-not $existing) { Write-Warning "$FileName is not in the Drive folder yet; uploading it as a new file (new share link)." }

Write-Host "Uploading to Drive folder $FolderId"
& $rclone copyto $setup $dest $flags --progress
if ($LASTEXITCODE -ne 0) { throw "Upload failed (exit code $LASTEXITCODE)." }

$id = & $rclone lsf $flags "${Remote}:" --files-only --include $FileName --format i
Write-Host "Uploaded $FileName (Drive file ID $id): https://drive.google.com/file/d/$id/view"
