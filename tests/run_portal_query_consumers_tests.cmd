@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_query_consumers mkdir tests\obj\portal_query_consumers
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalQueryConsumersTests.cpp src\Portal\PortalQueryConsumers.cpp /Fo:tests\obj\portal_query_consumers\ /Fe:tests\bin\PortalQueryConsumersTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalQueryConsumersTests.exe
