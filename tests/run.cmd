@echo off
rem Called from build.cmd test with the x64 MSVC environment initialized.
setlocal
cd /d "%~dp0.."
cl /nologo /std:c++17 /W4 /WX /utf-8 /O1 /DUNICODE /D_UNICODE /DNOMINMAX /Fo:build\retry.obj /Fe:build\retry.exe tests\retry.cpp user32.lib bcrypt.lib version.lib advapi32.lib || exit /b 1
build\retry.exe || exit /b 1
cl /nologo /std:c++17 /W4 /WX /utf-8 /O1 /EHsc /DUNICODE /D_UNICODE /DNOMINMAX /Fo:build\startup.obj /Fe:build\startup.exe tests\startup.cpp build\app.res winhttp.lib user32.lib bcrypt.lib version.lib advapi32.lib || exit /b 1
rc /nologo /fo build\candidate.res tests\candidate.rc || exit /b 1
link /nologo /out:build\candidate.exe build\startup.obj build\candidate.res winhttp.lib user32.lib bcrypt.lib version.lib advapi32.lib || exit /b 1
build\startup.exe
exit /b %errorlevel%
