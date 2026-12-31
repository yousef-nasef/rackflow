@echo off
setlocal

set "SRC=%~dp0RackFlow.vst3"
if not exist "%SRC%" set "SRC=%~dp0dist\RackFlow.vst3"

if not exist "%SRC%" (
    echo [ERROR] Could not find "RackFlow.vst3" next to this script or in "dist\".
    pause
    exit /b 1
)

echo Installing RackFlow VST3 for current user...
set "USER_VST3=%LOCALAPPDATA%\Programs\Common\VST3\RackFlow.vst3"
if not exist "%LOCALAPPDATA%\Programs\Common\VST3" mkdir "%LOCALAPPDATA%\Programs\Common\VST3"
xcopy /E /I /Y "%SRC%" "%USER_VST3%" >nul
if %ERRORLEVEL%==0 (
    echo [OK] Installed to "%USER_VST3%"
) else (
    echo [WARN] Failed copying to "%USER_VST3%"
)

echo.
echo Attempting system-wide install (requires Administrator)...
set "SYS_VST3=C:\Program Files\Common Files\VST3\RackFlow.vst3"
if not exist "C:\Program Files\Common Files\VST3" mkdir "C:\Program Files\Common Files\VST3" 2>nul
xcopy /E /I /Y "%SRC%" "%SYS_VST3%" >nul 2>&1
if %ERRORLEVEL%==0 (
    echo [OK] Installed to "%SYS_VST3%"
) else (
    echo [INFO] System-wide folder needs Administrator rights.
    echo        Right-click this script and choose "Run as administrator" if your DAW only scans C:\Program Files\Common Files\VST3.
)

echo.
echo Done! Open FL Studio -> Options -> Manage Plugins -> Find plugins.
pause
