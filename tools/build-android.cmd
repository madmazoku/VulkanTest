@echo off
setlocal
cd /d "%~dp0..\android"
if not defined JAVA_HOME set "JAVA_HOME=C:\Program Files\Android\Android Studio\jbr"
if not defined ANDROID_HOME set "ANDROID_HOME=C:\Android\SDK"
set "TASK=assembleDebug"
set "CONFIGURATION=debug"
if /i "%~1"=="release" (
    set "TASK=assembleRelease"
    set "CONFIGURATION=release"
)
call gradlew.bat %TASK% --console=plain --project-cache-dir "%~dp0..\out\android\gradle"
if errorlevel 1 exit /b %errorlevel%
if not defined VULKANTEST_PYTHON set "VULKANTEST_PYTHON=python"
"%VULKANTEST_PYTHON%" "%~dp0package_android.py" --configuration %CONFIGURATION%
exit /b %errorlevel%
