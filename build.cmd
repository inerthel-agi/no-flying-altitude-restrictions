@echo off
rem Builds build\no-flying-altitude-restrictions.asi with MSVC x64. Given the game's exe, it also tests the plugin on the code in it.
rem   build.cmd [path of game_scarlett_master.exe]
setlocal
set "GAME="
if not "%~1"=="" set "GAME=%~f1"
cd /d "%~dp0"
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1 || (echo MSVC x64 is missing & exit /b 1)
if not exist build mkdir build
set "FLAGS=/nologo /std:c++20 /O2 /MT /W4 /WX /permissive- /utf-8 /EHsc /arch:AVX /Ivise /Fobuild\"
cl %FLAGS% /LD src\plugin.cpp /Febuild\no-flying-altitude-restrictions.asi /link /NOIMPLIB /NOEXP || exit /b 1
if not defined GAME (echo Built, not tested: that takes the path of game_scarlett_master.exe & exit /b 0)
cl %FLAGS% tests\offline_test.cpp /Febuild\offline_test.exe || exit /b 1
build\offline_test.exe "%GAME%" build\no-flying-altitude-restrictions.asi
