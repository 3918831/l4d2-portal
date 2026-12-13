@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_dynamic_root_native mkdir tests\obj\portal_dynamic_root_native
cl /nologo /EHsc /std:c++17 /fp:strict /W4 /Od tests\PortalDynamicRootNativeTests.cpp src\Portal\PortalBrushModelCache.cpp src\Portal\PortalBrushModelSnapshot.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalBrushModelQuery.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalDynamicBox.cpp src\Portal\PortalDynamicModel.cpp src\Portal\PortalDynamicBrush.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalDynamicNative.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_dynamic_root_native\ /Fe:tests\bin\PortalDynamicRootNativeTests.exe
if errorlevel 1 exit /b %errorlevel%
exit /b %errorlevel%
