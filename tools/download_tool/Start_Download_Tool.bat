@echo off
setlocal DisableDelayedExpansion
if exist "%~dp0Lyo-D42-Download-Tool.exe" (
    start "" "%~dp0Lyo-D42-Download-Tool.exe"
    exit /b
)
if exist "%~dp0..\..\.pio\flasher-single\Lyo-D42-Download-Tool.exe" (
    start "" "%~dp0..\..\.pio\flasher-single\Lyo-D42-Download-Tool.exe"
    exit /b
)
rem A source checkout or an isolated BAT has no bundled executable.
chcp 65001 >nul
echo 请在打开的 Wiki 页面下载 Windows 工具，双击下载的 EXE 即可运行。
echo Download the Windows tool from the Wiki and double-click the EXE.
start "" "https://wiki.lygion.ai/reference/robots/lyo-d42/development/#restore-firmware"
pause
