@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_physical_input_native mkdir tests\obj\portal_physical_input_native
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /Od /fp:strict tests\PortalPhysicalInputNativeTests.cpp src\Portal\PortalStaticNative.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalPhysicalTraceValue.cpp src\Portal\PortalPointHull.cpp src\Portal\PortalPointSweep.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_physical_input_native\ /Fe:tests\bin\PortalPhysicalInputNativeTests.exe
exit /b %errorlevel%
