@echo off
rem release.bat VERSION, like release.bat v1.0.0. The version, system and processor are in the zip's name, by which
rem launchers (RecompLauncher) pick the file.
set "GAME_EXE=MXvsATV"
if "%~1"=="" (echo Usage: release.bat VERSION, like release.bat v1.0.0 & exit /b 1)
set "ZIP=MXvsATVUnleashed-Recompiled-%~1-Windows-x64.zip"
cd /d "%~dp0"
set "OUT=out\build\release"
if not exist recomplauncher.json (echo recomplauncher.json is missing & exit /b 1)
set "D3DCOMPILER=%ProgramFiles(x86)%\Windows Kits\10\Redist\D3D\x64\d3dcompiler_47.dll"
if not exist "%D3DCOMPILER%" (echo d3dcompiler_47.dll not found: install the Windows SDK from the Visual Studio Installer & exit /b 1)
rem the Visual C++ runtime beside the executable, so a fresh Windows install needs nothing more
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
for /d %%v in ("%VSDIR%\VC\Redist\MSVC\1*") do for /d %%c in ("%%v\x64\Microsoft.VC*.CRT") do set "VCRUNTIME=%%c"
if not exist "%VCRUNTIME%\vcruntime140.dll" (echo Visual C++ runtime not found: install Visual Studio with the C++ workload & exit /b 1)
if not exist "%OUT%\%GAME_EXE%.exe" call build.bat || exit /b 1
rem the configure step writes where the SDK is
if not exist "%OUT%\sdk_dir.txt" cmake --preset release >nul || exit /b 1
if not exist "%OUT%\sdk_dir.txt" echo %OUT%\sdk_dir.txt was not written, update the SDK. && exit /b 1
set /p SDK=<out\build\release\sdk_dir.txt
del /q "%ZIP%" 2>nul
rem an empty assets folder beside the exe, where the game (files or .iso) goes
rd /s /q "%OUT%\release" 2>nul
mkdir "%OUT%\release\assets"
rem only the runtime DLLs the executables import; xbe_recomp.exe needs its own copy, Windows only looks beside the
rem exe it starts
del /q "%OUT%\compiler\*.dll" 2>nul
for %%f in (msvcp140 vcruntime140 vcruntime140_1) do copy /y "%VCRUNTIME%\%%f.dll" "%OUT%\compiler\" >nul
rem the compiler folder without its work folder: no game code goes in the zip, the first start builds it
robocopy "%OUT%\compiler" "%OUT%\release\compiler" /E /XD work /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 echo Copying the compiler folder failed. && exit /b 1
rem recomplauncher.json goes at the top of the zip in every release: RecompLauncher reads it there
for %%f in ("%OUT%\%GAME_EXE%.exe" "%OUT%\dxcompiler.dll" "%OUT%\dxil.dll" README.md recomplauncher.json "%SDK%\THIRD_PARTY.txt" "%D3DCOMPILER%" "%VCRUNTIME%\msvcp140.dll" "%VCRUNTIME%\vcruntime140.dll" "%VCRUNTIME%\vcruntime140_1.dll") do copy /y "%%~f" "%OUT%\release\" >nul || (echo Copying %%~f failed. & exit /b 1)
rem nothing made from the game may be in the zip
dir /s /b "%OUT%\release" | findstr /i /r "\\%GAME_EXE%\.dll$ \.xbe$ \.iso$ \\x86_recomp\.[0-9] \\x86_func_mapping" && (echo Game files in the release folder. & exit /b 1)
rem Windows' own tar writes the zip
pushd "%OUT%\release"
set "NAMES="
setlocal enabledelayedexpansion
for /f "delims=" %%f in ('dir /b') do set "NAMES=!NAMES! "%%f""
"%SystemRoot%\System32\tar.exe" -a -c -f "%~dp0%ZIP%" !NAMES! || (echo The zip could not be written. & exit /b 1)
popd
echo %ZIP%
