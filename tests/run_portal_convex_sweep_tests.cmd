@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_convex_sweep mkdir tests\obj\portal_convex_sweep
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 tests\PortalConvexSweepTests.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_convex_sweep\ /Fe:tests\bin\PortalConvexSweepTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalConvexSweepTests.exe
