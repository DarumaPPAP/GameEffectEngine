# 展開した検証パッケージから実行する。配布用Editorの設定や作品は使用しない。
param(
    [ValidateSet('D3D11','D3D12','Vulkan')]
    [string[]]$Api = @('D3D11','D3D12','Vulkan'),
    [string]$Output = (Join-Path $PSScriptRoot ('Results-' + [guid]::NewGuid().ToString('N')))
)

$ErrorActionPreference = 'Stop'
$root = (New-Item -ItemType Directory -Path $Output).FullName
$cases = 'Hit','Area','Spatial3','Spatial4','Spatial5','Spatial6','Explosion','Barrier'
$backends = @('D3D11','D3D12','Vulkan' | Where-Object { $_ -in $Api })
foreach ($backend in $backends) {
    $work = Join-Path $root $backend
    Copy-Item -LiteralPath "$PSScriptRoot/Smoke" -Destination $work -Recurse
    $exe = Join-Path $work 'GameEffectEngine.exe'
    Copy-Item -LiteralPath "$work/Examples" -Destination "$work/Input-$backend" -Recurse
    $modes = '--effects-save','--effects-load','--area-load','--spatial','--spatial-load','--edit','--reload'
    if ($backends.Count -gt 1) { $modes += '--exchange','--return' }
    foreach ($mode in $modes) {
        if ($mode -eq '--reload') {
            Move-Item -LiteralPath "$work/Input-$backend" -Destination "$work/Moved-$backend"
        }
        $target = $backend
        if ($mode -eq '--exchange') {
            Copy-Item -LiteralPath "$work/Moved-$backend" -Destination "$work/CrossApi" -Recurse
            $target = $backends[([array]::IndexOf($backends, $backend) + 1) % $backends.Count]
            $options = '--materials','--cross-api'
        } elseif ($mode -eq '--return') {
            $options = '--materials','--cross-api','--reload'
        } elseif ($mode -in '--edit','--reload') {
            $options = '--materials',$mode
        } else {
            $options = '--matrix',$mode
        }
        $arguments = @('--smoke-test','--gpu') + $options + $target
        $process = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru
        if (!$process.WaitForExit(120000)) {
            $process.Kill()
            throw "$backend $mode $target timeout"
        }
        if ($process.ExitCode -ne 0) { throw "$backend $mode $target failed ($($process.ExitCode))" }
        Write-Host "$backend $mode $target verified"
    }
    for ($index = 0; $index -lt $cases.Length; ++$index) {
        $name = $cases[$index]
        $source = if ($index -lt 6) { "$name.png" } else { "$name-$backend.png" }
        $image = Get-Item -LiteralPath "$work/$source"
        if (!$image.Length) { throw "Empty capture $source" }
        $capture = '{0:D2}-{1}-{2}.png' -f ($index + 1),$backend,$name
        Copy-Item -LiteralPath $image.FullName -Destination "$root/$capture"
        [pscustomobject]@{
            Example = $index + 1
            API = $backend
            Test = 'Passed'
            HardwareReview = 'Pending'
            Capture = $capture
        } | Export-Csv -Path "$root/Matrix.csv" -NoTypeInformation -Encoding UTF8 -Append
    }
}
Write-Host "Editor regression completed. Hardware review pending. $root"
