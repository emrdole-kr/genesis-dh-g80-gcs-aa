@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul

echo ========================================================================
echo  Genesis DH -^> G80 2018 GCS + Android Auto SD Card Builder (WSL2)
echo ========================================================================
echo.

where wsl >nul 2>&1
if errorlevel 1 (
    echo [ERROR] WSL2 is required on Windows.
    echo Run in Administrator PowerShell: wsl --install -d Ubuntu
    pause
    exit /b 1
)

set "G80_WIN=%~1"
if "%G80_WIN%"=="" (
    set /p "G80_WIN=Enter path to GENESIS_G80_2018_DIS_GCS folder (or drag ^& drop here): "
)
set "G80_WIN=%G80_WIN:"=%"

if not exist "%G80_WIN%\HU\images\NP\rootfs.img" (
    echo [ERROR] Could not find "%G80_WIN%\HU\images\NP\rootfs.img"
    echo Make sure you selected the GENESIS_G80_2018_DIS_GCS folder from Hyundai Navigation Updater.
    pause
    exit /b 1
)

set "SCRIPT_DIR=%~dp0"
set "OUT_WIN=%SCRIPT_DIR%..\sd_output"

echo.
echo [INFO] Converting paths for WSL2...
for /f "usebackq delims=" %%i in (`wsl wslpath -u "%G80_WIN%"`) do set "G80_WSL=%%i"
for /f "usebackq delims=" %%i in (`wsl wslpath -u "%SCRIPT_DIR%build_sd_package.sh"`) do set "SH_WSL=%%i"
for /f "usebackq delims=" %%i in (`wsl wslpath -u "%OUT_WIN%"`) do set "OUT_WSL=%%i"

echo [INFO] Source : %G80_WSL%
echo [INFO] Output : %OUT_WSL%
echo.

wsl bash "%SH_WSL%" "%G80_WSL%" "%OUT_WSL%"
set "RC=%ERRORLEVEL%"

echo.
if "%RC%"=="0" (
    echo [SUCCESS] SD card package created at: %OUT_WIN%
    echo Copy all files inside sd_output\ to the root of your DH SD card.
) else (
    echo [FAILED] Builder exited with code %RC%.
)
pause
exit /b %RC%
