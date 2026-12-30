@echo off
cd /d "%~dp0"
"%~dp0NBT-FC-Route.exe"
set "result=%ERRORLEVEL%"
echo.
pause
exit /b %result%
