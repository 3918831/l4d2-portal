@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_studio_contents mkdir tests\obj\portal_studio_contents
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalStudioContentsTests.cpp src\Portal\PortalStudioContents.cpp /Fo:tests\obj\portal_studio_contents\ /Fe:tests\bin\PortalStudioContentsTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStudioContentsTests.exe
exit /b %errorlevel%
