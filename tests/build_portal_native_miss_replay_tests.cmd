@echo off
setlocal
if "%~1"=="" exit /b 1
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /EHsc /std:c++17 /W4 /Od /I"%~1" tests\PortalNativeMissReplayTests.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalStaticNative.cpp src\Portal\PortalStaticGeometry.cpp /Fo:"%~1\\" /Fe:"%~1\PortalNativeMissReplayTests.exe"
exit /b %errorlevel%
