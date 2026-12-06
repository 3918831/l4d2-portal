@echo off
setlocal
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_preparation mkdir tests\obj\portal_preparation
cl /nologo /EHsc /std:c++17 /W4 /Od /RTC1 tests\PortalGroupPreparationTests.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupPreparation.cpp /Fo:tests\obj\portal_preparation\ /Fe:tests\obj\portal_preparation\PortalGroupPreparationTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\obj\portal_preparation\PortalGroupPreparationTests.exe
exit /b %errorlevel%
