@echo off
rem Builds BluntFileBrowser (x64) and the setup zip. It needs Visual Studio 2019 or newer
rem with the "Desktop development with C++" workload.
setlocal
set "ROOT=%~dp0"
where nmake >nul 2>nul
if not errorlevel 1 if "%VSCMD_ARG_TGT_ARCH%"=="x64" goto build
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" echo Visual Studio was not found. & exit /b 1
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR echo The C++ tools of Visual Studio were not found. & exit /b 1
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

:build
call :part UI\FileManager || goto failed
call :part UI\GUI || goto failed
call :part Bundles\Format7zF || goto failed
call :part Bundles\SFXWin || goto failed
set "APP=%ROOT%BluntFileBrowser-Package\app"
if not exist "%APP%" mkdir "%APP%"
copy /y "%ROOT%CPP\7zip\UI\FileManager\x64\BluntFileBrowser.exe" "%APP%\" >nul || goto failed
copy /y "%ROOT%CPP\7zip\UI\GUI\x64\BzG.exe" "%APP%\" >nul || goto failed
copy /y "%ROOT%CPP\7zip\Bundles\Format7zF\x64\Bz.dll" "%APP%\" >nul || goto failed
copy /y "%ROOT%CPP\7zip\Bundles\SFXWin\x64\Bz.sfx" "%APP%\" >nul || goto failed
copy /y "%ROOT%DOC\License.txt" "%APP%\" >nul || goto failed
powershell -NoProfile -Command "Compress-Archive -Path '%ROOT%BluntFileBrowser-Package\*' -DestinationPath '%ROOT%BluntFileBrowser-Setup.zip' -Force" || goto failed
echo.
echo Done: BluntFileBrowser-Setup.zip
exit /b 0

:part
echo === %1
pushd "%ROOT%CPP\7zip\%1" || exit /b 1
nmake /nologo
set "RES=%ERRORLEVEL%"
popd
exit /b %RES%

:failed
echo.
echo The build failed.
exit /b 1
