[CmdletBinding()]
param(
    [string]$Subject = 'CN=GeoDark (壹次心)',
    [switch]$InstallMachineTrust,
    [switch]$Unblock
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot

function Find-SignTool {
    $cmd = Get-Command signtool.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $kits = 'C:\Program Files (x86)\Windows Kits\10\bin'
    if (Test-Path $kits) {
        $hit = Get-ChildItem $kits -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\signtool\.exe$' } |
            Sort-Object FullName -Descending | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    throw '未找到 signtool.exe，请安装 Windows 10/11 SDK。'
}

$signtool = Find-SignTool

$cert = Get-ChildItem Cert:\CurrentUser\My |
    Where-Object { $_.Subject -eq $Subject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date).AddDays(30) } |
    Sort-Object NotAfter -Descending | Select-Object -First 1

if (-not $cert) {
    Write-Host "正在创建自签代码签名证书: $Subject" -ForegroundColor Cyan
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject $Subject `
        -CertStoreLocation Cert:\CurrentUser\My -NotAfter (Get-Date).AddYears(5)
}

$cerPath = Join-Path $env:TEMP 'GeoDark-CodeSign.cer'
Export-Certificate -Cert $cert -FilePath $cerPath -Force | Out-Null
Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\CurrentUser\Root | Out-Null
Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\CurrentUser\TrustedPublisher | Out-Null

if ($InstallMachineTrust) {
    $cmdArgs = "Import-Certificate -FilePath '$cerPath' -CertStoreLocation Cert:\LocalMachine\Root | Out-Null; Import-Certificate -FilePath '$cerPath' -CertStoreLocation Cert:\LocalMachine\TrustedPublisher | Out-Null"
    Start-Process powershell -Verb RunAs -Wait -ArgumentList "-NoProfile -ExecutionPolicy Bypass -Command `"$cmdArgs`""
}

$targets = @()
$candidates = @(
    (Join-Path $repo 'build\Release\GeoDark.exe'),
    (Join-Path $repo 'build\Release\GeoDark.Apply.exe'),
    (Join-Path $repo 'ui\bin\x64\Release\GeoDarkUI.exe'),
    (Join-Path $repo 'build\stage\GeoDark.exe'),
    (Join-Path $repo 'build\stage\GeoDark.Apply.exe'),
    (Join-Path $repo 'build\stage\GeoDarkUI.exe')
)
foreach ($p in $candidates) { if (Test-Path $p) { $targets += $p } }
$distSetups = Get-ChildItem (Join-Path $repo 'dist') -Filter '*.exe' -ErrorAction SilentlyContinue
foreach ($f in $distSetups) { $targets += $f.FullName }

foreach ($t in $targets) {
    if ($Unblock) { Unblock-File -LiteralPath $t -ErrorAction SilentlyContinue }
    & $signtool sign /fd SHA256 /sha1 $cert.Thumbprint $t
    if ($LASTEXITCODE -ne 0) { throw "签名失败: $t" }
}

Write-Host "签名完成，共处理 $($targets.Count) 个文件。" -ForegroundColor Green
