@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_participant mkdir tests\obj\portal_participant
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalParticipantTests.cpp src\Portal\PortalParticipant.cpp /Fo:tests\obj\portal_participant\ /Fe:tests\bin\PortalParticipantTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalParticipantTests.exe
