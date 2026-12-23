@echo off
setlocal
powershell.exe -NoProfile -File "%~dp0file-associations.ps1"
if errorlevel 1 (
    echo Vexo registration failed. Check the message above.
    pause
    exit /b 1
)
pause
