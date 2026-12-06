@echo off
setlocal
if "%~1"=="" exit /b 1
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /EHsc /std:c++17 /W4 /Od /I"%~1" "%~dp0collision_capture_replay.cpp" /Fo:"%~1\collision_capture_replay.obj" /Fe:"%~1\collision_capture_replay.exe"
exit /b %errorlevel%
