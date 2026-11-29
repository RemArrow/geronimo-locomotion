@echo off
rem Builds the Locomotion GML plugin.
rem   build.bat            build into build\Locomotion\Locomotion.dll (and the test harness into build\tests)
rem   build.bat install    also copy the plugin into the game (refuses while the game runs)
rem Needs the GML SDK (..\ModLoader\include, or set GML_SDK) and Visual Studio 2022.
setlocal
set ROOT=%~dp0
set OUT=%ROOT%build
set SDK=%ROOT%external\gml\include
if not exist "%SDK%\GML\GML.hpp" set SDK=%ROOT%..\ModLoader\include
if defined GML_SDK set SDK=%GML_SDK%
set GAME=C:\Program Files (x86)\Steam\steamapps\common\GERONIMO\Geronimo\Binaries\Win64
if defined GML_GAME_DIR set GAME=%GML_GAME_DIR%
if not exist "%SDK%\GML\GML.hpp" (
  echo GML SDK not found at %SDK% - set GML_SDK
  exit /b 1
)
if not defined VCToolsInstallDir (
  call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
)
for %%D in ("%OUT%\obj" "%OUT%\Locomotion" "%OUT%\tests\LocomotionDev") do if not exist "%%~D" mkdir "%%~D"
set CFLAGS=/nologo /std:c++20 /O2 /MT /EHsc /W3 /Zi /DUNICODE /D_UNICODE /I"%SDK%"
cl %CFLAGS% /LD /Fo"%OUT%\obj\\" /Fd"%OUT%\obj\\" "%ROOT%src\Locomotion.cpp" /Fe"%OUT%\Locomotion\Locomotion.dll" /link /DEBUG /INCREMENTAL:NO || exit /b 1
if exist "%ROOT%tests\LocomotionDev\LocomotionDev.cpp" (
  cl %CFLAGS% /LD /Fo"%OUT%\obj\\" /Fd"%OUT%\obj\\" "%ROOT%tests\LocomotionDev\LocomotionDev.cpp" /Fe"%OUT%\tests\LocomotionDev\LocomotionDev.dll" /link /DEBUG /INCREMENTAL:NO || exit /b 1
)
for /r "%OUT%" %%F in (*.exp *.lib *.ilk) do del /q "%%F"
if /i "%1"=="install" (
  tasklist /FI "IMAGENAME eq Geronimo-Win64-Shipping.exe" | find /I "Geronimo-Win64" >nul && (
    echo Geronimo is running - close it first.
    exit /b 1
  )
  if not exist "%GAME%\GML\plugins\Locomotion" mkdir "%GAME%\GML\plugins\Locomotion"
  copy /y "%OUT%\Locomotion\Locomotion.dll" "%GAME%\GML\plugins\Locomotion\" >nul || exit /b 1
  copy /y "%ROOT%README.md" "%GAME%\GML\plugins\Locomotion\" >nul
  echo === installed to "%GAME%\GML\plugins\Locomotion"
)
echo === done
exit /b 0
