@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_brush_model_query_native mkdir tests\obj\portal_brush_model_query_native
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /W4 /Od tests\PortalBrushModelQueryNativeTests.cpp src\Portal\PortalBrushModelQuery.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalBrushModelSnapshot.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalDynamicNative.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_brush_model_query_native\ /Fe:tests\bin\PortalBrushModelQueryNativeTests.exe
exit /b %errorlevel%
