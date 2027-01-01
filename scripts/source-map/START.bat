@echo off
echo Tylko na postoju. Odczyt przypisania F3 i 00FC, bez zmiany zrodla.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0read.ps1"
pause
