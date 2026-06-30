$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$x64 = Join-Path $root 'native\virtual-camera\build\Release\VincentVirtualCameraRuntime.dll'
$x86 = Join-Path $root 'native\virtual-camera\build-x86\Release\VincentVirtualCameraRuntime.dll'

Write-Host "Unregistering vincent-native-visual-camera-v1 x64 and x86..."

if (Test-Path $x64) {
    Start-Process -FilePath "$env:windir\System32\regsvr32.exe" -ArgumentList @('/s', '/u', $x64) -Verb RunAs -Wait
}
if (Test-Path $x86) {
    Start-Process -FilePath "$env:windir\SysWOW64\regsvr32.exe" -ArgumentList @('/s', '/u', $x86) -Verb RunAs -Wait
}

Write-Host "Successfully unregistered vincent-native-visual-camera-v1."
