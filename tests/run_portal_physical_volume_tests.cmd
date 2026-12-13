@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_physical_volume mkdir tests\obj\portal_physical_volume
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /O2 /fp:fast tests\PortalPhysicalVolumeTests.cpp /Fo:tests\obj\portal_physical_volume\ /Fe:tests\bin\PortalPhysicalVolumeTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalPhysicalVolumeTests.exe
exit /b %errorlevel%
