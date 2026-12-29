@echo off
rem Called from build.cmd test with the x64 MSVC environment initialized.
setlocal
cd /d "%~dp0.."
cl /nologo /std:c++17 /W4 /WX /utf-8 /O1 /DUNICODE /D_UNICODE /DNOMINMAX /Fo:build\retry.obj /Fe:build\retry.exe tests\retry.cpp user32.lib bcrypt.lib version.lib advapi32.lib || exit /b 1
build\retry.exe
exit /b %errorlevel%
