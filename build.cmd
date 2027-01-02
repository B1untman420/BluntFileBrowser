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
call :aria2 || goto failed
powershell -NoProfile -Command "Compress-Archive -Path '%ROOT%BluntFileBrowser-Package\*' -DestinationPath '%ROOT%BluntFileBrowser-Setup.zip' -Force" || goto failed
echo.
echo Done: BluntFileBrowser-Setup.zip
exit /b 0

:aria2
rem The download engine is the official build of aria2. The checksum must match.
set "ARIA_EXE=be2099c214f63a3cb4954b09a0becd6e2e34660b886d4c898d260febfe9d70c2"
call :checksum "%APP%\aria2c.exe" %ARIA_EXE% && if exist "%APP%\aria2-License.txt" exit /b 0
set "ARIA=aria2-1.37.0-win-64bit-build1"
set "TMPD=%TEMP%\blunt-aria2-%RANDOM%"
mkdir "%TMPD%" || exit /b 1
curl -fsSL -o "%TMPD%\a.zip" "https://github.com/aria2/aria2/releases/download/release-1.37.0/%ARIA%.zip" || exit /b 1
call :checksum "%TMPD%\a.zip" 67d015301eef0b612191212d564c5bb0a14b5b9c4796b76454276a4d28d9b288 || exit /b 1
"%SystemRoot%\System32\tar.exe" -xf "%TMPD%\a.zip" -C "%TMPD%" || exit /b 1
copy /y "%TMPD%\%ARIA%\aria2c.exe" "%APP%\" >nul || exit /b 1
copy /y /b "%TMPD%\%ARIA%\COPYING" + "%TMPD%\%ARIA%\LICENSE.OpenSSL" "%APP%\aria2-License.txt" >nul || exit /b 1
rd /s /q "%TMPD%"
call :checksum "%APP%\aria2c.exe" %ARIA_EXE%
exit /b %ERRORLEVEL%

:checksum
if not exist %1 exit /b 1
"%SystemRoot%\System32\certutil.exe" -hashfile %1 SHA256 | "%SystemRoot%\System32\findstr.exe" /i /c:"%2" >nul
exit /b %ERRORLEVEL%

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
