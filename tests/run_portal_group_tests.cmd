@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_group mkdir tests\obj\portal_group
cl /nologo /EHsc /std:c++17 /W4 tests\PortalGroupTests.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalGroupPolicy.cpp /Fo:tests\obj\portal_group\ /Fe:tests\PortalGroupTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\PortalGroupTests.exe
