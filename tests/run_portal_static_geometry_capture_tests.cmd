@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_static_capture mkdir tests\obj\portal_static_capture
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalStaticGeometryCaptureTests.cpp src\Portal\PortalStaticGeometryCapture.cpp src\Portal\PortalStaticGeometry.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_static_capture\ /Fe:tests\bin\PortalStaticGeometryCaptureTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStaticGeometryCaptureTests.exe
