@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_native_identity mkdir tests\obj\portal_native_identity
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalNativeEntityIdentityTests.cpp src\Portal\PortalNativeEntityIdentity.cpp /Fo:tests\obj\portal_native_identity\ /Fe:tests\bin\PortalNativeEntityIdentityTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalNativeEntityIdentityTests.exe
