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

cl /nologo /utf-8 /std:c++17 /EHsc /W4 /WX /O2 /MT /LD ^
    client\probe_main.cpp ^
    /Fo:build\probe_main.obj ^
    /link /MACHINE:X86 user32.lib ^
    /OUT:build\VCGhostRaceProbe.asi
if errorlevel 1 (
    popd
    exit /b %errorlevel%
)
echo Built build\VCGhostRaceProbe.asi successfully.
popd
