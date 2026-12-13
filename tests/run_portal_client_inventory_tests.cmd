@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_client_inventory mkdir tests\obj\portal_client_inventory
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalClientInventoryTests.cpp src\Portal\PortalClientInventory.cpp /Fo:tests\obj\portal_client_inventory\ /Fe:tests\bin\PortalClientInventoryTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalClientInventoryTests.exe
exit /b %errorlevel%
