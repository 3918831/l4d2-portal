@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_terrain_oracle mkdir tests\obj\portal_terrain_oracle
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalTerrainOracleTests.cpp src\Portal\PortalQueryConsumers.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_terrain_oracle\ /Fe:tests\bin\PortalTerrainOracleTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalTerrainOracleTests.exe
