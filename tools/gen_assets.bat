@echo off
rem Builds tools\assetgen.cpp and regenerates every model, texture and sound in assets\
setlocal
cd /d "%~dp0.."
call "%~dp0..\vsenv.bat" || exit /b 1
if not exist build mkdir build
cl /nologo /std:c++17 /O2 /EHsc /W3 /Fobuild\ /Fe:build\assetgen.exe tools\assetgen.cpp || exit /b 1
build\assetgen.exe assets
