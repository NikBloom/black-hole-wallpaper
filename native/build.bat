@echo off
rem Builds bhwall.exe with the Visual Studio 2022 Build Tools (no other dependencies).
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
cl /nologo /D_CRT_SECURE_NO_WARNINGS /O2 /EHsc /std:c++17 /W3 /DUNICODE /D_UNICODE bhwall.cpp /Fe:bhwall.exe /link /MANIFEST:EMBED /MANIFESTINPUT:bhwall.manifest /SUBSYSTEM:WINDOWS user32.lib gdi32.lib opengl32.lib shcore.lib shell32.lib
