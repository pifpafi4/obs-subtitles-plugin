@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
cl /nologo /O2 /std:c++17 /EHsc /I "..\..\third_party\tinyasr\include" smoke_tinyasr.cpp "..\..\third_party\tinyasr\target\release\tinyasr.lib" ^
    kernel32.lib ntdll.lib ws2_32.lib bcrypt.lib advapi32.lib userenv.lib user32.lib /Fe:smoke_tinyasr.exe ^
    || exit /b 1
echo BUILD_OK
