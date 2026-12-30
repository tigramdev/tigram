@echo off
setlocal

set "REPO_DIR=%~dp0"
if "%REPO_DIR:~-1%"=="\" set "REPO_DIR=%REPO_DIR:~0,-1%"

set "API_ID=%~1"
set "API_HASH=%~2"
if "%API_ID%"=="" set "API_ID=611335"
if "%API_HASH%"=="" set "API_HASH=d524b414d21f4d37f08684c1df41ac9c"

set "VS_PATH=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
if exist "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" goto found_vs
set "VS_PATH=C:\Program Files\Microsoft Visual Studio\2022\Community"
if exist "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" goto found_vs
set "VS_PATH=C:\Program Files\Microsoft Visual Studio\18\Community"
if exist "%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat" goto found_vs

echo [ERROR] VS 2022 or VS 2026 C++ Build Tools not found.
exit /b 1

:found_vs
set "VSLANG=1033"
set "SKIP_DUMPSYMS=1"
set "VCVARS=%VS_PATH%\VC\Auxiliary\Build\vcvars64.bat"
echo [1/5] Initializing MSVC environment: %VS_PATH%
if exist "%VS_PATH%\VC\Tools\MSVC\14.44*" (
    call "%VCVARS%" -vcvars_ver=14.44
) else (
    call "%VCVARS%"
)
if errorlevel 1 exit /b 1

set "PATH=C:\Users\Tigran\.local\cmake\bin;%LOCALAPPDATA%\Microsoft\WinGet\Packages\Ninja-build.Ninja_Microsoft.Winget.Source_8wekyb3d8bbwe;%PATH%"
where cmake >nul 2>nul || goto no_cmake
where ninja >nul 2>nul || goto no_ninja
where git >nul 2>nul || goto no_git
goto tools_ok

:no_cmake
echo [ERROR] cmake not found in PATH.
exit /b 1
:no_ninja
echo [ERROR] ninja not found in PATH.
exit /b 1
:no_git
echo [ERROR] git not found in PATH.
exit /b 1

:tools_ok
echo [2/5] Checking submodules...
if not exist "%REPO_DIR%\Telegram\lib_base\CMakeLists.txt" (
    git -C "%REPO_DIR%" -c core.longpaths=true submodule update --init --recursive --depth 1
    if errorlevel 1 exit /b 1
)
if not exist "%REPO_DIR%\Telegram\lib_icu\CMakeLists.txt" (
    git -c core.longpaths=true clone --depth 1 https://github.com/AyuGram/lib_icu.git "%REPO_DIR%\Telegram\lib_icu"
    if errorlevel 1 exit /b 1
)

if not exist "%REPO_DIR%\..\Libraries" mkdir "%REPO_DIR%\..\Libraries"
if not exist "%REPO_DIR%\..\ThirdParty" mkdir "%REPO_DIR%\..\ThirdParty"
echo [3/5] Preparing TDesktop win64 libraries...
call "%REPO_DIR%\Telegram\build\prepare\win.bat" silent
if errorlevel 1 exit /b 1

echo [4/5] Configuring TiGram (x64, Release, Python Plugins ON)...
pushd "%REPO_DIR%\Telegram"
call configure.bat -G "Ninja Multi-Config" -D TDESKTOP_API_ID=%API_ID% -D TDESKTOP_API_HASH=%API_HASH% -D CMAKE_CONFIGURATION_TYPES=Release -D DESKTOP_APP_ENABLE_PLUGINS=ON -D DESKTOP_APP_DISABLE_CRASH_REPORTS=ON
if errorlevel 1 (
    popd
    exit /b 1
)
popd

echo [5/5] Building TiGram.exe (Release)...
cmake --build "%REPO_DIR%\out" --config Release --parallel
if errorlevel 1 exit /b 1

echo [DONE] TiGram build finished!
echo   EXE: %REPO_DIR%\out\Release\TiGram.exe
echo   SDK: %REPO_DIR%\out\Release\plugins_sdk
exit /b 0
