@echo off
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
if not exist tests\obj\portal_studio_revocation mkdir tests\obj\portal_studio_revocation
if not exist tests\bin mkdir tests\bin
cl /nologo /EHsc /std:c++17 /fp:strict /W4 tests\PortalStudioRevocationTests.cpp src\Portal\PortalBrushModelCache.cpp src\Portal\PortalBrushModelSnapshot.cpp src\Portal\PortalBrushResource.cpp src\Portal\PortalBrushModelQuery.cpp src\Portal\PortalConvexSweep.cpp src\Portal\PortalProductionEnvironment.cpp src\Portal\PortalProductionInput.cpp src\Portal\PortalProductionSnapshot.cpp src\Portal\PortalProfileGeometry.cpp src\Portal\PortalParticipant.cpp src\Portal\PortalParticipantQuery.cpp src\Portal\PortalQueryConsumers.cpp src\Portal\PortalPhysicalTraceValue.cpp src\Portal\PortalPointHull.cpp src\Portal\PortalPointSweep.cpp src\Portal\PortalLocalEnvironment.cpp src\Portal\PortalStaticQueryOwner.cpp src\Portal\PortalBrushMetadata.cpp src\Portal\PortalDisplacement.cpp src\Portal\PortalStaticQuery.cpp src\Portal\PortalStaticMetadata.cpp src\Portal\PortalStaticGeometry.cpp src\Portal\PortalGroupNative.cpp src\Portal\PortalGroupGeometry.cpp src\Portal\PortalApertureQuery.cpp src\Portal\PortalStudioCache.cpp src\Portal\PortalStudioContents.cpp src\Portal\PortalStudioContentsNative.cpp /Fo:tests\obj\portal_studio_revocation\ /Fe:tests\bin\PortalStudioRevocationTests.exe
if errorlevel 1 exit /b %errorlevel%
tests\bin\PortalStudioRevocationTests.exe
