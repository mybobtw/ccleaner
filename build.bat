@echo off
rem build.bat - MSVC x64 /MT build. Usage: build.bat [test]
rem Output: build\browser_cleaner.exe
rem Optional signing: set SIGN_SHA1=<certificate thumbprint in the CurrentUser\My store> before running.
rem Author: mybobtw (GitHub: https://github.com/mybobtw)
setlocal
cd /d "%~dp0"
rem Stops VsDevCmd.bat from starting powershell.exe to send telemetry (PowerShell is not allowed here).
set "VSCMD_SKIP_SENDTELEMETRY=1"
if defined VSCMD_VER goto compile
set "VSDIR="
if not exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" goto novs
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
for /f "usebackq delims=" %%i in (`.\vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
popd
if not defined VSDIR goto novs
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 goto fail
:compile
if not exist build mkdir build
if not exist build\obj mkdir build\obj
if not defined OUT set "OUT=build\browser_cleaner.exe"
set "CF=/nologo /O2 /MT /W4 /EHsc /utf-8 /std:c++17 /DUNICODE /D_UNICODE"
set "CORE=src\config_xml.cpp src\cleaner.cpp src\process.cpp src\sqlite_helper.cpp"
if /i "%~1"=="test" goto runtest
tasklist /fi "imagename eq browser_cleaner.exe" 2>nul | "%SystemRoot%\System32\find.exe" /i "browser_cleaner.exe" >nul
if not errorlevel 1 if "%OUT%"=="build\browser_cleaner.exe" echo [error] browser_cleaner.exe is running. Exit it first, then rebuild.& exit /b 1
cl /nologo /EHsc /Fo:build\obj\ /Fe:build\obj\genver.exe tools\genver.cpp >nul
if errorlevel 1 goto fail
build\obj\genver.exe build\obj\version.h
if errorlevel 1 goto fail
rc /nologo /c65001 /fo build\obj\app.res src\app.rc
if errorlevel 1 goto fail
cl %CF% /Fo:build\obj\ /Fe:%OUT% src\main.cpp src\gui.cpp src\tray.cpp src\scheduler.cpp %CORE% build\obj\app.res /link /SUBSYSTEM:WINDOWS /MACHINE:X64 user32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib
if errorlevel 1 goto fail
if not defined SIGN_SHA1 goto nosign
set "SIGNTOOL="
pushd "%ProgramFiles(x86)%\Windows Kits\10\bin"
for /f "delims=" %%s in ('dir /b /s signtool.exe ^| %SystemRoot%\System32\findstr.exe /i "\\x64\\"') do set "SIGNTOOL=%%s"
popd
if not defined SIGNTOOL echo [error] signtool.exe not found. Install the Windows SDK.
if not defined SIGNTOOL goto fail
"%SIGNTOOL%" sign /sha1 %SIGN_SHA1% /fd SHA256 /d "Browser Cleaner" "%OUT%"
if errorlevel 1 goto fail
echo Signed: %OUT%
:nosign
set "SHA="
for /f "skip=1 tokens=*" %%h in ('certutil -hashfile "%OUT%" SHA256') do if not defined SHA set "SHA=%%h"
for %%f in ("%OUT%") do set "SHANAME=%%~nxf"
set "SHA=%SHA: =%"
>"%OUT%.sha256" echo %SHA% *%SHANAME%
echo SHA-256: %SHA%
echo OK: %OUT%
exit /b 0
:runtest
cl %CF% /Fo:build\obj\ /Fe:build\test_core.exe tests\test_core.cpp src\scheduler.cpp %CORE% /link /SUBSYSTEM:CONSOLE /MACHINE:X64 user32.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib
if errorlevel 1 goto fail
build\test_core.exe
exit /b %errorlevel%
:novs
echo [error] MSVC x64 toolchain not found. Install:
echo   winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --passive"
:fail
exit /b 1
