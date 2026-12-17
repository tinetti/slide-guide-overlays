# Unregisters the slide-guide-overlays OpenXR API layer (every registered copy, machine-wide and per-user).

$ErrorActionPreference = 'Stop'

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    Write-Host 'Requesting administrator rights to unregister the layer...'
    Start-Process powershell.exe -Verb RunAs -Wait -ArgumentList '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`""
    return
}

$removed = 0
foreach ($key in 'HKLM:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit', 'HKCU:\SOFTWARE\Khronos\OpenXR\1\ApiLayers\Implicit') {
    if (-not (Test-Path $key)) { continue }
    (Get-Item $key).Property | Where-Object { $_ -like '*XR_APILAYER_slideguide_overlay.json' } | ForEach-Object {
        Remove-ItemProperty -Path $key -Name $_
        Write-Host "Removed: $_"
        $removed++
    }
}
if ($removed -eq 0) { Write-Host 'The layer was not registered.' }
Start-Sleep -Seconds 3
