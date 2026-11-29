@echo off
setlocal
cd /d "%~dp0.."
if not defined ANDROID_HOME set "ANDROID_HOME=C:\Android\SDK"
set "ADB=%ANDROID_HOME%\platform-tools\adb.exe"
"%ADB%" install -r out\android\build\app\outputs\apk\debug\app-debug.apk
if errorlevel 1 exit /b 1
"%ADB%" shell am start -n org.vulkantest.app/.MainActivity
exit /b %errorlevel%
