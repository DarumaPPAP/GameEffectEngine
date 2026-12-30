@echo off
setlocal EnableExtensions
cd /d "%~dp0" || exit /b 1
if not exist "Rendering.exe" exit /b 1
set "RUN=Results-%RANDOM%-%RANDOM%"
mkdir "%RUN%" || exit /b 1
copy /y Revision.txt "%RUN%\Revision.txt" >nul
powershell.exe -NoProfile -Command "Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber | Format-List; Get-CimInstance Win32_Processor | Select-Object Name | Format-List; Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion | Format-List" >"%RUN%\Machine.txt"
set "RD=%ProgramFiles%\RenderDoc\renderdoccmd.exe"
if not "%~1"=="" if /i not "%~1"=="--capture" set "RD=%~f1"
if defined GEE_UNATTENDED set "RD=%CD%\NoCapture"
set "FAIL=0"
for %%A in (D3D11 D3D12 Vulkan) do call :measure %%A
call "%~dp0CollectMetrics.cmd" "%RUN%"
if errorlevel 1 (
    echo csv=incomplete>>"%RUN%\Status.txt"
    set "FAIL=1"
)
echo Reopening D3D11...
Rendering.exe D3D11 >"%RUN%\Reopen.log" 2>&1
set "CODE=%errorlevel%"
>>"%RUN%\Status.txt" echo reopen_D3D11=%CODE%
if not "%CODE%"=="0" set "FAIL=1"
if "%~1"=="" (
    echo capture=skipped>>"%RUN%\Status.txt"
) else if exist "%RD%" (
    for %%A in (D3D11 D3D12 Vulkan) do call :capture %%A
) else (
    echo RenderDoc missing. Capture skipped.
    echo capture=missing_renderdoc>>"%RUN%\Status.txt"
    set "FAIL=1"
)
type "%RUN%\Status.txt"
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; Compress-Archive -Path ('./'+$env:RUN+'/*') -DestinationPath ($env:RUN+'.zip')"
if errorlevel 1 set "FAIL=1"
echo Results: %RUN%.zip
echo Captures are separate. No files were uploaded.
if not defined GEE_UNATTENDED pause
exit /b %FAIL%

:measure
echo Measuring %1...
Rendering.exe %1 --measure >"%RUN%\%1.log" 2>&1
set "CODE=%errorlevel%"
>>"%RUN%\Status.txt" echo measure_%1=%CODE%
if not "%CODE%"=="0" set "FAIL=1"
exit /b 0

:capture
echo Capturing %1...
"%RD%" capture -w -d "%CD%" -c "%CD%\%RUN%-%1" "%CD%\Rendering.exe" %1 --capture >"%RUN%\Capture-%1.log" 2>&1
if errorlevel 1 goto capturefailed
if not exist "%RUN%-%1*.rdc" goto capturefailed
dir /b "%RUN%-%1*.rdc" >>"%RUN%\Status.txt"
echo capture_%1=recorded>>"%RUN%\Status.txt"
exit /b 0
:capturefailed
echo capture_%1=failed>>"%RUN%\Status.txt"
set "FAIL=1"
exit /b 0
