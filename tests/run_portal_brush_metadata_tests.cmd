@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_brush_metadata mkdir tests\obj\portal_brush_metadata
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /W4 tests\PortalBrushMetadataTests.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_brush_metadata\ /Fe:tests\bin\PortalBrushMetadataTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalBrushMetadataTests.exe
