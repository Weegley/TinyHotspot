@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER (
 for /f "tokens=*" %%v in ('"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do call "%%v\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 -no_logo
)
if not exist build mkdir build
rc /nologo /fo build\app.res app.rc || exit /b 1
cl /nologo /c /std:c++17 /W4 /utf-8 /O1 /Oi /GL /Gy /Gw /GS- /GR- /Zl /DUNICODE /D_UNICODE /DNOMINMAX /Fo:build\ main.cpp hotspot.cpp updates.cpp || exit /b 1
link /nologo /out:TinyHotspot.exe /subsystem:windows /entry:entry /nodefaultlib /ltcg /opt:ref,icf /dynamicbase /nxcompat /highentropyva /manifest:embed build\main.obj build\hotspot.obj build\updates.obj build\app.res kernel32.lib user32.lib gdi32.lib shell32.lib advapi32.lib runtimeobject.lib winhttp.lib bcrypt.lib version.lib || exit /b 1
dumpbin /nologo /dependents TinyHotspot.exe
if /i "%~1"=="test" (
  call tests\run.cmd || exit /b 1
)
