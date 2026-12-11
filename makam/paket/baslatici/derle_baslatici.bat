@echo off
chcp 65001 >nul
setlocal EnableExtensions

rem TurkScore başlatıcısı: builds TurkScore.exe (the launcher at the top of the Windows zip) into
rem this folder with the Visual Studio C++ tools. No Qt; the program it starts is the real TurkScore.

pushd "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VS_DIR="
if exist "%VSWHERE%" for /f "usebackq tokens=*" %%i in (`call "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_DIR=%%i"
if not defined VS_DIR (
    echo Visual Studio C++ araçları bulunamadı.
    popd
    exit /b 1
)
call "%VS_DIR%\VC\Auxiliary\Build\vcvars64.bat" >nul

rc /nologo /c65001 /fo turkscore_baslatici.res turkscore_baslatici.rc || goto :fail
cl /nologo /std:c++17 /O2 /MT /EHsc /utf-8 /DUNICODE /D_UNICODE turkscore_baslatici.cpp turkscore_baslatici.res ^
   /Fe:TurkScore.exe /link /SUBSYSTEM:WINDOWS user32.lib || goto :fail
del /q turkscore_baslatici.obj turkscore_baslatici.res 2>nul
echo TurkScore.exe hazır: %CD%\TurkScore.exe
popd
exit /b 0

:fail
echo Başlatıcı derlenemedi.
popd
exit /b 1
