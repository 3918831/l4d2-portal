@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_studio_lifetime mkdir tests\obj\portal_studio_lifetime
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalStudioLifetimeTests.cpp /Fo:tests\obj\portal_studio_lifetime\ /Fe:tests\bin\PortalStudioLifetimeTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStudioLifetimeTests.exe
exit /b %errorlevel%
