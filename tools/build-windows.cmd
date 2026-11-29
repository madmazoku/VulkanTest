@echo off
setlocal
cd /d "%~dp0.."
set "PRESET=windows-debug"
if not "%~1"=="" set "PRESET=%~1"
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
set "CMAKE=%VSROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not defined VULKANTEST_VERSION for /f "usebackq tokens=*" %%v in ("VERSION") do set "VULKANTEST_VERSION=%%v"
"%CMAKE%" --preset "%PRESET%" "-DVULKANTEST_VERSION=%VULKANTEST_VERSION%"
if errorlevel 1 exit /b 1
"%CMAKE%" --build --preset "%PRESET%" -j 12
exit /b %errorlevel%
