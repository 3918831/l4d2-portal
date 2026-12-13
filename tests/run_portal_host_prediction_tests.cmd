@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_host_prediction mkdir tests\obj\portal_host_prediction
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalHostPredictionTests.cpp src\Portal\PortalHostPrediction.cpp src\Portal\PortalParticipant.cpp src\Portal\PortalClientInventory.cpp /Fo:tests\obj\portal_host_prediction\ /Fe:tests\bin\PortalHostPredictionTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalHostPredictionTests.exe
