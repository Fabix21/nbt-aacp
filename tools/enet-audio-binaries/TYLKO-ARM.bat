@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0pull-f32.ps1" -ArmOnly
set "result=%ERRORLEVEL%"
echo.
pause
exit /b %result%
