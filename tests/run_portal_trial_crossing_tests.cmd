@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_trial_crossing mkdir tests\obj\portal_trial_crossing
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /I src tests\PortalTrialCrossingTests.cpp src\Portal\PortalTrialCrossing.cpp src\Portal\PortalEntryTrial.cpp src\Portal\PortalExitProbe.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalTransitionDecision.cpp src\Portal\PortalTransform.cpp src\Util\Math\Math.cpp /Fo:tests\obj\portal_trial_crossing\ /Fe:tests\bin\PortalTrialCrossingTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalTrialCrossingTests.exe
exit /b %errorlevel%
