@echo off
rem Run from the repository root. This builds an isolated research probe only.
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist ".superpowers\sdd\2026-10-10-portal-official-mechanism-rebuild.zh-CN" mkdir ".superpowers\sdd\2026-10-10-portal-official-mechanism-rebuild.zh-CN"
cl /nologo /EHsc /std:c++17 /W4 /Od docs\research\portal-official-rebuild\evidence\collision_probe.cpp /Fo:.superpowers\sdd\2026-10-10-portal-official-mechanism-rebuild.zh-CN\collision_probe.obj /Fe:.superpowers\sdd\2026-10-10-portal-official-mechanism-rebuild.zh-CN\collision_probe.exe
exit /b %errorlevel%
