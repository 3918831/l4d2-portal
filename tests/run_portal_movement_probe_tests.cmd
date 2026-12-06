@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_movement_probe mkdir tests\obj\portal_movement_probe
cl.exe /nologo /EHsc /std:c++17 tests\PortalMovementProbeTests.cpp /Fo:tests\obj\portal_movement_probe\ /Fe:tests\PortalMovementProbeTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\PortalMovementProbeTests.exe
