@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_geometry_calibration mkdir tests\obj\portal_geometry_calibration
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalGeometryCalibrationTests.cpp src\Portal\PortalGeometryCalibration.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_geometry_calibration\ /Fe:tests\bin\PortalGeometryCalibrationTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalGeometryCalibrationTests.exe
