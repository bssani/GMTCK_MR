@echo off
rem Double-click to print the targets and cards of Saved\StudyMarks.csv, or drop such a file on this one.
setlocal
set "PY=C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
if not exist "%PY%" set "PY=py"
"%PY%" "%~dp0StudyMarks.py" %*
if errorlevel 1 pause
