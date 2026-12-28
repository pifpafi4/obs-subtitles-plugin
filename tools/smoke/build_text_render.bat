@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
cl /nologo /O2 /std:c++17 /EHsc /utf-8 /I "..\..\src" /I "..\..\src\libs" test_text_render.cpp ..\..\src\text-render.cpp /Fe:test_text_render.exe ^
    || exit /b 1
echo BUILD_OK
