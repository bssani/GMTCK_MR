@echo off
rem Double-click to open the touch screen page. Move the window to the touch screen, then press Full screen.
set "PAGE=%~dp0..\Web\Infotainment\index.html"
for %%I in ("%PAGE%") do set "PAGE=%%~fI"
start "" msedge --app="file:///%PAGE:\=/%"
if errorlevel 1 pause
