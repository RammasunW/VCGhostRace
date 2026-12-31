@echo off
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
if not defined VSPATH (
    echo ERROR: Visual Studio C++ build tools not found.
    exit /b 1
)
set "VSINSTALLDIR="
set "VCINSTALLDIR="
call "%VSPATH%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 (
    echo ERROR: vcvars32.bat failed for "%VSPATH%".
    exit /b %errorlevel%
)

pushd "%~dp0"
if not exist build mkdir build

echo [1/5] Building VCGhostRaceProbe.asi...
cl /nologo /utf-8 /std:c++17 /EHsc /W4 /WX /O2 /MT /LD ^
    client\probe_main.cpp ^
    /Fo:build\probe_main.obj ^
    /link /MACHINE:X86 user32.lib ^
    /OUT:build\VCGhostRaceProbe.asi
if errorlevel 1 goto fail

echo [2/5] Building VCGhostRaceServer.exe...
cl /nologo /utf-8 /std:c++17 /EHsc /W4 /WX /O2 /MT ^
    server\main.cpp ^
    /Fo:build\server_main.obj ^
    /link /MACHINE:X86 ws2_32.lib ^
    /OUT:build\VCGhostRaceServer.exe
if errorlevel 1 goto fail
copy /y server\server.ini build\server.ini >nul

echo [3/5] Building VCGhostRace.asi...
cl /nologo /utf-8 /std:c++17 /EHsc /W4 /WX /O2 /MT /LD ^
    client\dllmain.cpp ^
    client\net_client.cpp ^
    client\interpolation.cpp ^
    client\img_archive.cpp ^
    client\ghost_assets.cpp ^
    client\ghost_render.cpp ^
    client\ui_window.cpp ^
    client\lobby_window.cpp ^
    /Fo:build\ ^
    /link /MACHINE:X86 user32.lib gdi32.lib comctl32.lib ws2_32.lib ^
    /OUT:build\VCGhostRace.asi
if errorlevel 1 goto fail
copy /y client\VCGhostRace.ini build\VCGhostRace.ini >nul

echo [4/5] Building loopback_check.exe...
cl /nologo /utf-8 /std:c++17 /EHsc /W4 /WX /O2 /MT ^
    tools\loopback_check.cpp ^
    client\interpolation.cpp ^
    client\img_archive.cpp ^
    /Fo:build\ ^
    /link /MACHINE:X86 ws2_32.lib ^
    /OUT:build\loopback_check.exe
if errorlevel 1 goto fail

echo [5/5] Building fake_peer.exe...
cl /nologo /utf-8 /std:c++17 /EHsc /W4 /WX /O2 /MT ^
    tools\fake_peer.cpp ^
    /Fo:build\fake_peer.obj ^
    /link /MACHINE:X86 ws2_32.lib ^
    /OUT:build\fake_peer.exe
if errorlevel 1 goto fail

echo All targets built cleanly in build\.
popd
exit /b 0

:fail
popd
exit /b 1
