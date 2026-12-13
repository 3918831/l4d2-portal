@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_entity_ray mkdir tests\obj\portal_entity_ray
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalEntityRayTests.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_entity_ray\ /Fe:tests\bin\PortalEntityRayTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalEntityRayTests.exe
exit /b %errorlevel%
