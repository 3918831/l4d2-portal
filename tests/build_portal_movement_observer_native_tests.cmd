@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_movement_observer_native mkdir tests\obj\portal_movement_observer_native
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalMovementObserverNativeTests.cpp src\Portal\PortalMovementList.cpp src\Portal\PortalMovementLeaves.cpp src\Portal\PortalMovementCommand.cpp src\Portal\PortalParticipant.cpp src\Portal\PortalBspData.cpp src\Portal\PortalBspQuery.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalMovementRay.cpp src\Portal\PortalMovementFilter.cpp src\Portal\PortalQueryComparisonPolicy.cpp src\Portal\PortalQueryConsumers.cpp src\Portal\PortalCandidateOrder.cpp src\Portal\PortalDynamicQuery.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_movement_observer_native\ /Fe:tests\bin\PortalMovementObserverNativeTests.exe
exit /b %errorlevel%
