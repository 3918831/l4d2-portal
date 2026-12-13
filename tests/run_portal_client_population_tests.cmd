@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_client_population mkdir tests\obj\portal_client_population
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalClientPopulationTests.cpp src\Portal\PortalClientPopulation.cpp src\Portal\PortalClientDelivery.cpp src\Portal\PortalClientInventory.cpp src\Portal\PortalNativeEntityIdentity.cpp /Fo:tests\obj\portal_client_population\ /Fe:tests\bin\PortalClientPopulationTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalClientPopulationTests.exe
exit /b %errorlevel%
