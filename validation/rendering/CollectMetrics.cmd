@echo off
setlocal
set "GEE_RESULTS=%~f1"
if not exist "%GEE_RESULTS%\Status.txt" exit /b 1
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $dir=$env:GEE_RESULTS; $status=Get-Content -LiteralPath (Join-Path $dir 'Status.txt'); $ok=$true; $csv=@('api,path,mode,time_ns,metric_name,samples,median,p95'); foreach ($api in 'D3D11','D3D12','Vulkan') { $rows=@(Get-Content -LiteralPath (Join-Path $dir ($api+'.log')) | ForEach-Object { if ($_ -match '^(?:\x1b\[[0-9;]*m)*metric,(.+)$') { $api+','+$Matches[1] } }); $csv+=$rows; if ($status -contains ('measure_'+$api+'=0') -and $rows.Count -ne 58) { $ok=$false; Write-Warning ($api+' incomplete metrics') } }; Set-Content -LiteralPath (Join-Path $dir 'Metrics.csv') -Value $csv -Encoding ASCII; if (!$ok) { exit 1 }"
exit /b %errorlevel%
