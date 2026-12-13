@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_production mkdir tests\obj\portal_production
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /W4 tests\PortalProductionSnapshotTests.cpp src\Portal\PortalProductionSnapshot.cpp src\Portal\PortalSharedCalibration.cpp src\Portal\PortalModelAperture.cpp src\Portal\PortalGeometryCalibration.cpp src\Portal\PortalProfileGeometry.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalDisplacement.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalStaticGeometry.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalApertureQuery.cpp /Fo:tests\obj\portal_production\ /Fe:tests\bin\PortalProductionSnapshotTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalProductionSnapshotTests.exe
