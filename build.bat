@echo off
rem Command-line build: produces bin\DerelictStation.exe (Release, x64)
setlocal
cd /d "%~dp0"
call "%~dp0vsenv.bat" || exit /b 1
if not exist build\obj mkdir build\obj
if not exist bin mkdir bin
cl /nologo /std:c++17 /O2 /EHsc /W3 /MP /D_CRT_SECURE_NO_WARNINGS /Fobuild\obj\ /Fe:bin\DerelictStation.exe ^
   src\main.cpp src\scenes.cpp src\model.cpp src\shader.cpp src\hud.cpp src\audio.cpp src\gl_loader.cpp ^
   /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib opengl32.lib winmm.lib || exit /b 1
echo Built bin\DerelictStation.exe
