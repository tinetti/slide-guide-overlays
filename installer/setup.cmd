@echo off
rem Entry point run by the IExpress package. IExpress may be a 32-bit process, and a 32-bit
rem PowerShell would write the VR layer registration into the WOW6432Node registry view, so
rem use the 64-bit PowerShell through Sysnative when it exists.
set "PS=%windir%\System32\WindowsPowerShell\v1.0\powershell.exe"
if exist "%windir%\Sysnative\WindowsPowerShell\v1.0\powershell.exe" set "PS=%windir%\Sysnative\WindowsPowerShell\v1.0\powershell.exe"
"%PS%" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0setup.ps1"
