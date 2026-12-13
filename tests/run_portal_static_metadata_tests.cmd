@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_static_metadata mkdir tests\obj\portal_static_metadata
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalStaticMetadataTests.cpp src\Portal\PortalStaticMetadata.cpp /Fo:tests\obj\portal_static_metadata\ /Fe:tests\bin\PortalStaticMetadataTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStaticMetadataTests.exe
