@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_movement_order mkdir tests\obj\portal_movement_order
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalMovementOrderTests.cpp src\Portal\PortalQueryConsumers.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_movement_order\ /Fe:tests\bin\PortalMovementOrderTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalMovementOrderTests.exe %*
exit /b %errorlevel%
