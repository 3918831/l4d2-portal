@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_studio_cache mkdir tests\obj\portal_studio_cache
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalStudioCacheTests.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_studio_cache\ /Fe:tests\bin\PortalStudioCacheTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStudioCacheTests.exe
