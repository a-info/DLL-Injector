@echo off
setlocal EnableExtensions

REM ============================================================================
REM  DLL Injector - Release build + VMProtect pack + Authenticode sign
REM  This project produces a GUI EXE (not a DLL), so VMProtect/sign run on the
REM  executable. Ship the *.vmp.exe; the raw .exe is only VMProtect input.
REM ============================================================================

set "ROOT=%~dp0"
set "SLN=%ROOT%DLL_Injector.sln"
set "REL=%ROOT%Release"
set "IN_EXE=DLL Injector.exe"
set "OUT_EXE=DLL Injector.vmp.exe"
set "VMP_PROJ=DLL Injector.vmp"

set "VMP=C:\Users\Silent\Desktop\DEV\_igetintopc.com_VMProtect_Ultimate_3_x86\VMProtect_Con.exe"
set "CERT=BD048D9394BEC259E81766E78AC5982195D3DEE5"
set "TS=http://timestamp.digicert.com"

set "MSBUILD="
if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" set "MSBUILD=C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
if not defined MSBUILD if exist "C:\Program Files\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe" set "MSBUILD=C:\Program Files\Microsoft Visual Studio\2022\Professional\MSBuild\Current\Bin\MSBuild.exe"
if not defined MSBUILD if exist "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe" set "MSBUILD=C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Current\Bin\MSBuild.exe"

set "SIGNTOOL=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\signtool.exe"
if not exist "%SIGNTOOL%" set "SIGNTOOL="
if not defined SIGNTOOL for /f "delims=" %%i in ('where /r "C:\Program Files (x86)\Windows Kits\10\bin" signtool.exe 2^>nul') do if not defined SIGNTOOL set "SIGNTOOL=%%i"

echo ============================================================
echo  [1/4] Pre-flight
echo ============================================================
if not exist "%SLN%"    goto :nosln
if not exist "%VMP%"    goto :novmp
if not defined MSBUILD  goto :nobs
if not defined SIGNTOOL goto :nosig
echo  MSBuild   : %MSBUILD%
echo  VMProtect : %VMP%
echo  SignTool  : %SIGNTOOL%
echo.

REM Release any lock on the output EXE so Rebuild can overwrite it (avoids LNK1168).
taskkill /f /im "DLL Injector.exe" >nul 2>&1

echo ============================================================
echo  [2/4] Build (Release x64)
echo ============================================================
pushd "%ROOT%"
"%MSBUILD%" "%SLN%" /t:Rebuild /p:Configuration=Release /p:Platform=x64 /nodeReuse:false /m /v:minimal
set "RC=%ERRORLEVEL%"
popd
if not "%RC%"=="0" goto :buildfail
if not exist "%REL%\%IN_EXE%" goto :nodll
echo.

echo ============================================================
echo  [3/4] VMProtect (pack + memory/import/resource protection)
echo ============================================================
pushd "%REL%"
if exist "%VMP_PROJ%" (
    "%VMP%" "%IN_EXE%" "%OUT_EXE%" -pf "%VMP_PROJ%"
) else (
    echo  [WARN] No "%VMP_PROJ%" profile found - packing with VMProtect defaults.
    echo  [WARN] Open the raw EXE in VMProtect GUI and save a .vmp next to this
    echo  [WARN] output for real virtualization / mutation / import protection.
    "%VMP%" "%IN_EXE%" "%OUT_EXE%"
)
set "RC=%ERRORLEVEL%"
popd
if not "%RC%"=="0" goto :vmpfail
if not exist "%REL%\%OUT_EXE%" goto :novmpout
echo.

echo ============================================================
echo  [4/4] Sign protected EXE  (sign MUST be after VMProtect)
echo ============================================================
"%SIGNTOOL%" sign /sha1 %CERT% /fd SHA256 /tr %TS% /td SHA256 /d "DLL Injector" "%REL%\%OUT_EXE%"
if errorlevel 1 goto :signfail
echo.

"%SIGNTOOL%" verify /pa "%REL%\%OUT_EXE%" >nul 2>&1
if errorlevel 1 goto :verifyfail

echo ============================================================
echo  RELEASE READY
for %%f in ("%REL%\%OUT_EXE%") do echo   File : %%~nxf  (%%~zf bytes)
echo   Path : "%REL%\%OUT_EXE%"
echo   Status: Signed + Verified (CN=A! Shop)
echo   Ship THIS file. The raw .exe is only VMProtect input.
echo ============================================================
endlocal
exit /b 0

:nosln      echo [ERROR] Solution not found: "%SLN%"            & goto :fail
:novmp      echo [ERROR] VMProtect_Con.exe not found: "%VMP%"   & goto :fail
:nobs       echo [ERROR] MSBuild.exe not found (VS 2022?)       & goto :fail
:nosig      echo [ERROR] signtool.exe not found in Windows Kits & goto :fail
:buildfail  echo [ERROR] Build failed (exit %RC%)               & goto :fail
:nodll      echo [ERROR] Build produced no "%IN_EXE%"           & goto :fail
:vmpfail    echo [ERROR] VMProtect failed (exit %RC%)           & goto :fail
:novmpout   echo [ERROR] VMProtect produced no "%OUT_EXE%"      & goto :fail
:signfail   echo [ERROR] Signing failed                         & goto :fail
:verifyfail echo [ERROR] Signature verify failed                & goto :fail
:fail
echo.
echo Build aborted.
endlocal
exit /b 1
