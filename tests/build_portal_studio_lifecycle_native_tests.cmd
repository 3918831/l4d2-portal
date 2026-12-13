@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_studio_lifecycle_native mkdir tests\obj\portal_studio_lifecycle_native
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /Od tests\PortalStudioLifecycleNativeTests.cpp /Fo:tests\obj\portal_studio_lifecycle_native\ /Fe:tests\bin\PortalStudioLifecycleNativeTests.exe
exit /b %errorlevel%
