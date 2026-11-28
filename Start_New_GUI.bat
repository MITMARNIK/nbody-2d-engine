@echo off
cd /d "%~dp0"
if exist "build\gui\nbody_gui.exe" (
    start "" "build\gui\nbody_gui.exe"
) else (
    echo Executable build\gui\nbody_gui.exe not found. Please build the project first.
    pause
)
