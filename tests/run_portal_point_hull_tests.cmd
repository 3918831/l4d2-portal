@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_point_hull mkdir tests\obj\portal_point_hull
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /W4 /Od /fp:strict tests\PortalPointHullTests.cpp src\Portal\PortalPointHull.cpp src\Portal\PortalGroupGeometry.cpp /Fo:tests\obj\portal_point_hull\ /Fe:tests\bin\PortalPointHullTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalPointHullTests.exe
exit /b %errorlevel%
