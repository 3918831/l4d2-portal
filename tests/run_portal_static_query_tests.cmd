@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_static_query mkdir tests\obj\portal_static_query
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalStaticQueryTests.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_static_query\ /Fe:tests\bin\PortalStaticQueryTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStaticQueryTests.exe
