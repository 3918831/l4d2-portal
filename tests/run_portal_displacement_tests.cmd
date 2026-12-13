@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_displacement mkdir tests\obj\portal_displacement
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /W4 tests\PortalDisplacementTests.cpp src\Portal\PortalDisplacement.cpp src\Portal\PortalStaticGeometry.cpp src\Portal\PortalPhysicalTraceValue.cpp src\Portal\PortalPointHull.cpp src\Portal\PortalPointSweep.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalLocalEnvironment.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalApertureQuery.cpp /Fo:tests\obj\portal_displacement\ /Fe:tests\bin\PortalDisplacementTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalDisplacementTests.exe
