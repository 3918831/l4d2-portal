@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_brush_resource mkdir tests\obj\portal_brush_resource
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalBrushResourceTests.cpp src\Portal\PortalBrushResource.cpp /Fo:tests\obj\portal_brush_resource\ /Fe:tests\bin\PortalBrushResourceTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalBrushResourceTests.exe
