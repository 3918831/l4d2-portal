@echo off
setlocal
if "%~1"=="" exit /b 1
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cl /nologo /EHsc /std:c++17 /fp:strict /W4 tests\PortalDisplacementNativeTests.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalPhysicalTraceValue.cpp src\Portal\PortalPointHull.cpp src\Portal\PortalPointSweep.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalLocalEnvironment.cpp src\Portal\PortalStaticQueryOwner.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalDisplacement.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalStaticGeometry.cpp src\Portal\PortalApertureQuery.cpp /Fo:"%~1\\" /Fe:"%~1\PortalDisplacementNativeTests.exe"
exit /b %errorlevel%
