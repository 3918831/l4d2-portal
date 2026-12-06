@echo off
setlocal
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /Od /RTC1 tests\PortalConsumerProbeAbiTests.cpp /Fo:tests\bin\PortalConsumerProbeAbiTests.obj /Fe:tests\bin\PortalConsumerProbeAbiTests.exe
if errorlevel 1 exit /b 1
tests\bin\PortalConsumerProbeAbiTests.exe
