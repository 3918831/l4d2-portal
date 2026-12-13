@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_model_pose mkdir tests\obj\portal_model_pose
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalModelPoseCaptureTests.cpp src\Portal\PortalModelPoseCapture.cpp /Fo:tests\obj\portal_model_pose\ /Fe:tests\bin\PortalModelPoseCaptureTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalModelPoseCaptureTests.exe
