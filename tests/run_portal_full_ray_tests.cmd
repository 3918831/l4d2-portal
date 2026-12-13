@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_full_ray mkdir tests\obj\portal_full_ray
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalFullRayTests.cpp src\Portal\PortalCandidateOrder.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_full_ray\ /Fe:tests\bin\PortalFullRayTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalFullRayTests.exe %*
exit /b %errorlevel%
