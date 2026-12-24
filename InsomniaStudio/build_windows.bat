@echo off
setlocal
REM ============================================================================
REM  Builds "Insomnia Studio.vst3" on Windows and (optionally) installs it.
REM
REM  You need (one-time):
REM    1. Visual Studio 2022 (Community is free) with the "Desktop development with C++" workload
REM    2. CMake  https://cmake.org/download/   (tick "Add CMake to the system PATH")
REM    3. Git    https://git-scm.com/download/win  (CMake uses it to download JUCE)
REM
REM  Then double-click this file. The first build downloads JUCE and takes a few minutes.
REM ============================================================================
cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
    echo [!] CMake was not found. Install it from https://cmake.org/download/ and tick "Add to PATH".
    pause & exit /b 1
)
where git >nul 2>nul
if errorlevel 1 (
    echo [!] Git was not found. Install it from https://git-scm.com/download/win
    pause & exit /b 1
)

echo.
echo === Configuring ===
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
    echo [!] Configure failed. Is Visual Studio 2022 with the C++ workload installed?
    pause & exit /b 1
)

echo.
echo === Building (Release) ===
cmake --build build --config Release --target InsomniaStudio_VST3 --parallel
if errorlevel 1 (
    echo [!] Build failed. Scroll up for the first error.
    pause & exit /b 1
)

set "OUT=%~dp0build\InsomniaStudio_artefacts\Release\VST3\Insomnia Studio.vst3"
echo.
echo Built: %OUT%
echo.

set /p INSTALL=Install it into C:\Program Files\Common Files\VST3 now? (needs Administrator) [y/N]:
if /i "%INSTALL%"=="y" (
    xcopy /E /I /Y "%OUT%" "%CommonProgramFiles%\VST3\Insomnia Studio.vst3\" >nul
    if errorlevel 1 (
        echo [!] Copy failed. Right-click this file and choose "Run as administrator", or copy the folder by hand.
    ) else (
        echo Installed. In FL Studio: Options ^> Manage plugins ^> Find plugins ^(or "Start scan"^).
    )
)
pause
