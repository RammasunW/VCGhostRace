@echo off
setlocal
pushd "%~dp0"

call build.bat
if errorlevel 1 goto fail

echo Running loopback and fuzz verification...
build\loopback_check.exe
if errorlevel 1 goto fail

set "VER=v0.4.0"
set "PKG=release\VCGhostRace-JP-%VER%"
if exist "%PKG%" rmdir /s /q "%PKG%"
if exist "%PKG%.zip" del /q "%PKG%.zip"
mkdir "%PKG%\client"
mkdir "%PKG%\server"
mkdir "%PKG%\docs"

copy /y build\VCGhostRace.asi "%PKG%\client\VCGhostRace.asi" >nul
copy /y client\VCGhostRace.ini "%PKG%\client\VCGhostRace.ini" >nul
copy /y build\VCGhostRaceServer.exe "%PKG%\server\VCGhostRaceServer.exe" >nul
copy /y server\server.ini "%PKG%\server\server.ini" >nul
copy /y README.md "%PKG%\README.md" >nul
copy /y README.zh-CN.md "%PKG%\README.zh-CN.md" >nul
copy /y docs\FUTURE_REPLAY_FORMAT.md "%PKG%\docs\FUTURE_REPLAY_FORMAT.md" >nul

powershell -NoProfile -Command "Compress-Archive -Path '%PKG%\*' -DestinationPath '%PKG%.zip' -Force"
if errorlevel 1 goto fail

echo Release package ready: %PKG%.zip
popd
exit /b 0

:fail
popd
exit /b 1
