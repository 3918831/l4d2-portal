@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_dynamic_box mkdir tests\obj\portal_dynamic_box
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalDynamicBoxTests.cpp src\Portal\PortalDynamicBox.cpp src\Portal\PortalDynamicModel.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalDynamicNative.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_dynamic_box\ /Fe:tests\bin\PortalDynamicBoxTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalDynamicBoxTests.exe
