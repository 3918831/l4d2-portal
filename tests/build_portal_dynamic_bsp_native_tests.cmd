@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_dynamic_bsp_native mkdir tests\obj\portal_dynamic_bsp_native
cl /nologo /EHsc /std:c++17 /W4 /Od tests\PortalDynamicBspNativeTests.cpp src\Portal\PortalDynamicBrush.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalDynamicNative.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_dynamic_bsp_native\ /Fe:tests\bin\PortalDynamicBspNativeTests.exe
exit /b %errorlevel%
