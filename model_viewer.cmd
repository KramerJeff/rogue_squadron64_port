@echo off
title Model viewer
cd /d "%~dp0"
echo Starting the model viewer. Close this window to stop it.
wsl -d Ubuntu-24.04 bash tools/port/model_viewer/view.sh --open
if errorlevel 1 pause
