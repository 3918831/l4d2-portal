@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_physical_contents mkdir tests\obj\portal_physical_contents
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /Od /fp:strict tests\PortalPhysicalContentsTests.cpp src\Portal\PortalPhysicalTraceValue.cpp src\Portal\PortalPointHull.cpp src\Portal\PortalPointSweep.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_physical_contents\ /Fe:tests\bin\PortalPhysicalContentsTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalPhysicalContentsTests.exe
exit /b %errorlevel%
