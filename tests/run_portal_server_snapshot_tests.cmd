@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_server_snapshot mkdir tests\obj\portal_server_snapshot
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalServerSnapshotTests.cpp src\Portal\PortalServerSnapshot.cpp src\Portal\PortalLocalDelivery.cpp src\Portal\PortalClientPopulation.cpp src\Portal\PortalClientDelivery.cpp src\Portal\PortalClientInventory.cpp src\Portal\PortalNativeEntityIdentity.cpp /Fo:tests\obj\portal_server_snapshot\ /Fe:tests\bin\PortalServerSnapshotTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalServerSnapshotTests.exe
exit /b %errorlevel%
