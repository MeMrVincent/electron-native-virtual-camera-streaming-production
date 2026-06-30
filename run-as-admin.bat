@echo off
title Vincent Virtual Camera Studio - Admin Launcher
cd /d "%~dp0"

:: Check if currently running with Administrator privileges
net session >nul 2>&1
if %errorLevel% == 0 (
    echo [OK] Administrator privileges confirmed. Launching Vincent Virtual Camera Studio...
    npm start
) else (
    echo Requesting Administrator elevation to allow driver registration...
    powershell -Command "Start-Process -FilePath 'cmd.exe' -ArgumentList '/c \"cd /d %~dp0 && npm start\"' -Verb RunAs"
)
