$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$x64 = Join-Path $root 'native\virtual-camera\build\Release\VincentVirtualCameraRuntime.dll'
$x86 = Join-Path $root 'native\virtual-camera\build-x86\Release\VincentVirtualCameraRuntime.dll'

if (-not (Test-Path $x64)) { throw "Missing x64 DLL: $x64" }
if (-not (Test-Path $x86)) { throw "Missing x86 DLL: $x86" }

Write-Host "Registering vincent-native-visual-camera-v1 x64 and x86..."

Start-Process -FilePath "$env:windir\System32\regsvr32.exe" -ArgumentList @('/s', $x64) -Verb RunAs -Wait
Start-Process -FilePath "$env:windir\SysWOW64\regsvr32.exe" -ArgumentList @('/s', $x86) -Verb RunAs -Wait

Write-Host "Successfully registered vincent-native-visual-camera-v1."
