@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_movement_command mkdir tests\obj\portal_movement_command
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalMovementCommandTests.cpp src\Portal\PortalMovementCommand.cpp src\Portal\PortalParticipant.cpp src\Portal\PortalMovementLeaves.cpp src\Portal\PortalBspData.cpp src\Portal\PortalBspQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalMovementFilter.cpp src\Portal\PortalMovementList.cpp src\Portal\PortalQueryComparisonPolicy.cpp src\Portal\PortalCandidateOrder.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_movement_command\ /Fe:tests\bin\PortalMovementCommandTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalMovementCommandTests.exe %*
exit /b %errorlevel%
