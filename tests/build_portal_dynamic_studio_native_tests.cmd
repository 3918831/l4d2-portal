@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_dynamic_studio_native mkdir tests\obj\portal_dynamic_studio_native
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /Od /MP4 tests\PortalDynamicStudioNativeTests.cpp src\Portal\PortalStudioDispatch.cpp src\Portal\PortalDynamicStudio.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalDynamicPhysics.cpp src\Portal\PortalDynamicBrush.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalDynamicBox.cpp src\Portal\PortalDynamicModel.cpp src\Portal\PortalDynamicNative.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_dynamic_studio_native\ /Fe:tests\bin\PortalDynamicStudioNativeTests.exe
exit /b %errorlevel%
