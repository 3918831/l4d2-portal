@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_production_job mkdir tests\obj\portal_production_job
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalProductionJobTests.cpp src\Portal\PortalProductionJob.cpp src\Portal\PortalProductionInput.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalApertureQuery.cpp /Fo:tests\obj\portal_production_job\ /Fe:tests\bin\PortalProductionJobTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalProductionJobTests.exe
