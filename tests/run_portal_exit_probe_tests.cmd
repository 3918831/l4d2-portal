@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_exit_probe mkdir tests\obj\portal_exit_probe
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalExitProbeTests.cpp src\Portal\PortalExitProbe.cpp src\Portal\PortalEntryTrial.cpp src\Portal\PortalTransitionDecision.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalPointHull.cpp src\Portal\PortalPointSweep.cpp /Fo:tests\obj\portal_exit_probe\ /Fe:tests\bin\PortalExitProbeTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalExitProbeTests.exe
exit /b %errorlevel%
