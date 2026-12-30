@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0trial.ps1"
set "trial_rc=%ERRORLEVEL%"
echo.
pause
exit /b %trial_rc%
