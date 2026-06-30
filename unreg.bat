@echo off
title Vincent Virtual Camera Studio - Driver Uninstaller
cd /d "%~dp0"

:: Check for Administrator privileges
net session >nul 2>&1
if %errorLevel% == 0 (
    echo ---------------------------------------------------
    echo   Unregistering Virtual Camera...
    echo ---------------------------------------------------
    
    set "DLL_PATH=native\virtual-camera\build\Release\VincentVirtualCameraRuntime.dll"
    set "DLL_PATH_X86=native\virtual-camera\build-x86\Release\VincentVirtualCameraRuntime.dll"
    
    :: Adaptive detection if running within resources directory after packaged installation
    if exist "resources\%DLL_PATH%" (
        set "DLL_PATH=resources\%DLL_PATH%"
        set "DLL_PATH_X86=resources\%DLL_PATH_X86%"
    )
    
    regsvr32.exe /s /u "%DLL_PATH%"
    regsvr32.exe /s /u "%DLL_PATH_X86%"
    
    echo ===================================================
    echo   [SUCCESS] Virtual Camera unregistered successfully!
    echo ===================================================
    echo.
    pause
) else (
    echo Requesting Administrator privileges...
    powershell -Command "Start-Process -FilePath 'cmd.exe' -ArgumentList '/c \"cd /d %~dp0 && \"%~f0\"\"' -Verb RunAs"
)

