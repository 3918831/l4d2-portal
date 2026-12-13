@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_movement_filter mkdir tests\obj\portal_movement_filter
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalMovementFilterTests.cpp src\Portal\PortalMovementFilter.cpp src\Portal\PortalQueryComparisonPolicy.cpp src\Portal\PortalCandidateOrder.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_movement_filter\ /Fe:tests\bin\PortalMovementFilterTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalMovementFilterTests.exe %*
exit /b %errorlevel%
