@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_query_comparison mkdir tests\obj\portal_query_comparison
cl.exe /nologo /EHsc /std:c++17 tests\PortalQueryComparisonTests.cpp src\Portal\PortalQueryComparisonPolicy.cpp /Fo:tests\obj\portal_query_comparison\ /Fe:tests\PortalQueryComparisonTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\PortalQueryComparisonTests.exe
