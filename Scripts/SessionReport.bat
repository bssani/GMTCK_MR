@echo off
rem Double-click to report on Saved\XRRecord, or drop a folder of recordings on this file.
setlocal
set "PY=C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
if not exist "%PY%" set "PY=py"
"%PY%" "%~dp0SessionReport.py" %*
if errorlevel 1 pause
