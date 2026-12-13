@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_dynamic_physical_volume mkdir tests\obj\portal_dynamic_physical_volume
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /W4 tests\PortalDynamicPhysicalVolumeTests.cpp src\Portal\PortalDynamicPhysics.cpp src\Portal\PortalDynamicStudio.cpp src\Portal\PortalDynamicModel.cpp src\Portal\PortalDynamicBox.cpp src\Portal\PortalDynamicBrush.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalDynamicNative.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_dynamic_physical_volume\ /Fe:tests\bin\PortalDynamicPhysicalVolumeTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalDynamicPhysicalVolumeTests.exe
