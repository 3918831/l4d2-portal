@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_studio_contents_cache mkdir tests\obj\portal_studio_contents_cache
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalStudioContentsCacheTests.cpp src\Portal\PortalStudioContents.cpp src\Portal\PortalStudioContentsNative.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_studio_contents_cache\ /Fe:tests\bin\PortalStudioContentsCacheTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStudioContentsCacheTests.exe
exit /b %errorlevel%
