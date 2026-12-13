@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_triangle_sweep mkdir tests\obj\portal_triangle_sweep
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /fp:strict tests\PortalTriangleSweepTests.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_triangle_sweep\ /Fe:tests\bin\PortalTriangleSweepTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalTriangleSweepTests.exe
exit /b %errorlevel%
