@echo off
REM Minimal build script to compile Linux version using WSL + CMake

setlocal enabledelayedexpansion

echo ========================================
echo Building NatTypeTester (Linux via WSL)
echo ========================================
echo.

:: Check WSL availability
where wsl >nul 2>nul
if %ERRORLEVEL% neq 0 (
    echo ERROR: WSL not found.
    echo Install: wsl --install
    pause
    exit /b 1
)

:: Check if WSL distribution is installed
wsl -- echo "" >nul 2>nul
if %ERRORLEVEL% neq 0 (
    echo ERROR: No WSL distribution configured.
    echo Install Ubuntu: wsl --install -d Ubuntu
    pause
    exit /b 1
)

:: Check for required build tools in WSL
echo Checking build tools...
set TOOLS_MISSING=0
wsl bash -c "command -v cmake" >nul 2>nul || set TOOLS_MISSING=1
wsl bash -c "command -v g++" >nul 2>nul || set TOOLS_MISSING=1
wsl bash -c "command -v make" >nul 2>nul || set TOOLS_MISSING=1

if %TOOLS_MISSING%==1 (
    echo Build tools not found in WSL.
    echo.
    echo Installing: cmake, g++, make...
    echo This may take a few minutes...
    echo.
    
    wsl sudo apt update
    if !ERRORLEVEL! neq 0 (
        echo ERROR: apt update failed.
        pause
        exit /b 1
    )
    
    wsl sudo apt install -y cmake g++ make
    if !ERRORLEVEL! neq 0 (
        echo ERROR: Installation failed.
        pause
        exit /b 1
    )
    
    echo.
    echo Build tools installed successfully.
    echo.
) else (
    echo Build tools OK.
    echo.
)

:: Build directory and type
set BUILD_DIR=build-linux-wsl
set BUILD_TYPE=Release
if "%1"=="debug" set BUILD_TYPE=Debug
if "%1"=="Debug" set BUILD_TYPE=Debug
if "%1"=="-d" set BUILD_TYPE=Debug

echo Configuration: %BUILD_TYPE%
echo.

:: Ensure build directory exists
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"

:: Convert current path to WSL path
for /f "delims=" %%i in ('wsl wslpath -u "%CD:\=/%"') do set "WSL_DIR=%%i"

:: Configure with CMake
echo [1/2] Configuring...
wsl bash -c "cd '%WSL_DIR%' && cmake -S . -B '%BUILD_DIR%' -DCMAKE_BUILD_TYPE=%BUILD_TYPE% -G 'Unix Makefiles'"
if %ERRORLEVEL% neq 0 (
    echo ERROR: Configuration failed.
    pause
    exit /b 1
)

:: Build
echo [2/2] Building...
wsl bash -c "cd '%WSL_DIR%' && cmake --build '%BUILD_DIR%' -- -j$(nproc)"
if %ERRORLEVEL% neq 0 (
    echo ERROR: Build failed.
    pause
    exit /b 1
)

:: Done
echo.
echo ========================================
echo Build complete!
echo ========================================
echo Binary: %BUILD_DIR%\NatTypeTester
echo Run: wsl ./%BUILD_DIR%/NatTypeTester
echo.
pause
exit /b 0
