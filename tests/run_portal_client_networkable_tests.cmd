@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_client_networkable mkdir tests\obj\portal_client_networkable
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W3 tests\PortalClientNetworkableTests.cpp /Fo:tests\obj\portal_client_networkable\ /Fe:tests\bin\PortalClientNetworkableTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalClientNetworkableTests.exe
exit /b %errorlevel%
