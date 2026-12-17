# Registers the slide-guide-overlays OpenXR API layer so the OpenXR loader puts it into iRacing.
# Run it from the folder that holds slide-guide-xr-layer.dll and XR_APILAYER_slideguide_overlay.json
# (the build output folder, e.g. x64\Release). Re-run it if you move that folder.
#
# The layer is registered machine-wide (HKLM, needs admin) like other VR overlays: the OpenXR loader
# ignores per-user registrations for elevated apps, and older loaders never read them at all.

$ErrorActionPreference = 'Stop'

$manifest = Join-Path $PSScriptRoot 'XR_APILAYER_slideguide_overlay.json'
$dll      = Join-Path $PSScriptRoot 'slide-guide-xr-layer.dll'
foreach ($f in $manifest, $dll) {
    if (-not (Test-Path $f)) { throw "Missing $f. Build the solution and run this script from the build output folder." }
}

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    Write-Host 'Requesting administrator rights to register the layer...'
    Start-Process powershell.exe -Verb RunAs -Wait -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`""
    return
}

$key = 'HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit'
if (-not (Test-Path $key)) { New-Item -Path $key -Force | Out-Null }

# Remove stale registrations of this layer from other folders
(Get-Item $key).Property | Where-Object { $_ -like '*XR_APILAYER_slideguide_overlay.json' -and $_ -ne $manifest } | ForEach-Object {
    Remove-ItemProperty -Path $key -Name $_
    Write-Host "Removed old registration: $_"
}

New-ItemProperty -Path $key -Name $manifest -PropertyType DWord -Value 0 -Force | Out-Null
Write-Host "Registered OpenXR layer: $manifest"
Write-Host 'Restart iRacing (in OpenXR mode) for it to take effect.'
Start-Sleep -Seconds 3
