@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_brush_model_cache mkdir tests\obj\portal_brush_model_cache
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /W4 tests\PortalBrushModelCacheTests.cpp src\Portal\PortalBrushModelCache.cpp src\Portal\PortalBrushModelSnapshot.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalBrushModelQuery.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_brush_model_cache\ /Fe:tests\bin\PortalBrushModelCacheTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalBrushModelCacheTests.exe
