@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_brush_model_query mkdir tests\obj\portal_brush_model_query
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalBrushModelQueryTests.cpp src\Portal\PortalBrushModelQuery.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_brush_model_query\ /Fe:tests\bin\PortalBrushModelQueryTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalBrushModelQueryTests.exe
