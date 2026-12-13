@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_profile_geometry mkdir tests\obj\portal_profile_geometry
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalProfileGeometryTests.cpp src\Portal\PortalProfileGeometry.cpp src\Portal\PortalStaticGeometry.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_profile_geometry\ /Fe:tests\bin\PortalProfileGeometryTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalProfileGeometryTests.exe
