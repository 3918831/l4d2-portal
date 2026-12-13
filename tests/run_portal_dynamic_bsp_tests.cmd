@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_dynamic_bsp mkdir tests\obj\portal_dynamic_bsp
cl /nologo /EHsc /std:c++17 /W4 /Od tests\PortalDynamicBspTests.cpp src\Portal\PortalDynamicBrush.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalDynamicNative.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_dynamic_bsp\ /Fe:tests\bin\PortalDynamicBspTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalDynamicBspTests.exe
exit /b %errorlevel%
