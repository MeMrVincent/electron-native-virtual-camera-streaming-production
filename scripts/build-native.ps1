$ErrorActionPreference = 'Stop'

$root    = Split-Path -Parent $PSScriptRoot
$vcam    = Join-Path $root 'native\virtual-camera'
$writer  = Join-Path $root 'native\media-service'

# Find VS Build Tools (supports 2022 / 2019)
$vsdev = $null
$candidates = @(
  "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat",
  "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat",
  "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\Common7\Tools\VsDevCmd.bat",
  "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2022\BuildTools\Common7\Tools\VsDevCmd.bat",
  "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\BuildTools\Common7\Tools\VsDevCmd.bat"
)
foreach ($c in $candidates) {
  if (Test-Path $c) { $vsdev = $c; break }
}
if (-not $vsdev) { throw 'VS Build Tools not found. Install VS2022 C++ Desktop workload.' }

Write-Host "Using VS: $vsdev"

# Build virtual camera DLL (x64)
Write-Host '[1/3] Building VincentVirtualCamera x64...'
cmd.exe /d /s /c ('"' + $vsdev + '" -arch=x64 -host_arch=x64 && cmake -S "' + $vcam + '" -B "' + $vcam + '\build" -A x64 && cmake --build "' + $vcam + '\build" --config Release')
if ($LASTEXITCODE -ne 0) { throw 'x64 DLL build failed' }

# Build virtual camera DLL (x86, for 32-bit client compatibility)
Write-Host '[2/3] Building VincentVirtualCamera x86...'
cmd.exe /d /s /c ('"' + $vsdev + '" -arch=x86 -host_arch=x64 && cmake -S "' + $vcam + '" -B "' + $vcam + '\build-x86" -A Win32 && cmake --build "' + $vcam + '\build-x86" --config Release')
if ($LASTEXITCODE -ne 0) { throw 'x86 DLL build failed' }

# Build Frame Writer (x64 only)
Write-Host '[3/3] Building VincentFrameWriter...'
cmd.exe /d /s /c ('"' + $vsdev + '" -arch=x64 -host_arch=x64 && cmake -S "' + $writer + '" -B "' + $writer + '\build" -A x64 && cmake --build "' + $writer + '\build" --config Release')
if ($LASTEXITCODE -ne 0) { throw 'FrameWriter build failed' }

Write-Host 'All native components built successfully!'
Write-Host "  x64 DLL : $vcam\build\Release\VincentVirtualCameraRuntime.dll"
Write-Host "  x86 DLL : $vcam\build-x86\Release\VincentVirtualCameraRuntime.dll"
Write-Host "  Writer  : $writer\build\Release\VincentFrameWriter.exe"
