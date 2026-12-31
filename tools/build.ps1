[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',
    [switch]$SkipTests,
    [switch]$SkipInstaller
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$version = (Get-Content (Join-Path $repo 'VERSION') -Raw).Trim()

$versionedFiles = @(
    'README.md',
    'installer\GeoDark.iss',
    'ui\GeoDarkUI.manifest',
    'ui\GeoDarkUI.rc',
    'ui\MainWindow.xaml'
)
foreach ($relative in $versionedFiles) {
    $text = Get-Content (Join-Path $repo $relative) -Raw
    if ($text -notmatch [regex]::Escape($version)) {
        throw "版本一致性校验失败：$relative 未包含 VERSION 中的 $version。"
    }
}

function Ensure-MediumIntegrity {
    $label = (icacls $repo 2>&1 | Select-String 'Mandatory Label\Low' -SimpleMatch)
    if ($label) {
        Write-Host '== 完整性标签：检测到 Low，正在校正为 Medium ==' -ForegroundColor Yellow
        cmd /c "icacls `"$repo`" /setintegritylevel (OI)(CI)Medium /C /Q" | Out-Null
    }
}

function Find-CMake {
    $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw '未找到 cmake.exe，请安装 CMake 3.21 或更高版本。'
}

function Find-MSBuild {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $installPath = & $vswhere -latest -products * -property installationPath
        if ($installPath) {
            $candidate = Join-Path $installPath 'Msbuild\Current\Bin\MSBuild.exe'
            if (Test-Path $candidate) { return $candidate }
        }
    }
    $cmd = Get-Command msbuild.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw '未找到 MSBuild.exe，请安装 Visual Studio C++ 桌面开发工具。'
}

function Find-MakePri {
    $kits = 'C:\Program Files (x86)\Windows Kits\10\bin'
    if (Test-Path $kits) {
        $hit = Get-ChildItem $kits -Recurse -Filter makepri.exe -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match '\\x64\\makepri\.exe$' } |
            Sort-Object FullName -Descending | Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    $cmd = Get-Command makepri.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw '未找到 makepri.exe，请安装 Windows 10/11 SDK。'
}

function Find-ISCC {
    $candidates = @(
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
    )
    foreach ($p in $candidates) {
        if (Test-Path $p) { return $p }
    }
    $cmd = Get-Command iscc.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw '未找到 Inno Setup 6 (ISCC.exe)。'
}

Ensure-MediumIntegrity

$cmake = Find-CMake
$msbuild = Find-MSBuild
$buildDir = Join-Path $repo 'build'
$stageDir = Join-Path $buildDir 'stage'
$uiOutDir = Join-Path $repo "ui\bin\x64\$Configuration"

Write-Host "== 1. 配置并编译后台守护进程 GeoDark.exe ($Configuration) ==" -ForegroundColor Cyan
& $cmake -S $repo -B $buildDir -A x64
if ($LASTEXITCODE -ne 0) { throw "CMake 配置失败 (exit $LASTEXITCODE)" }

$manifest = Join-Path $buildDir 'geodark.manifest'
if (-not (Test-Path $manifest) -or ((Get-Content $manifest -Raw) -notmatch 'version="\d+\.\d+\.\d+\.\d+"')) {
    throw "清单版本校验失败: $manifest"
}

& $cmake --build $buildDir --config $Configuration
if ($LASTEXITCODE -ne 0) { throw "后台编译失败 (exit $LASTEXITCODE)" }

if (-not $SkipTests) {
    Write-Host "== 2. 运行单元测试 ==" -ForegroundColor Cyan
    $ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
    & $ctest --test-dir $buildDir -C $Configuration --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "单元测试失败 (exit $LASTEXITCODE)" }
}

Write-Host "== 3. 编译 WinUI 3 桌面配置程序 GeoDarkUI.exe ($Configuration|x64) ==" -ForegroundColor Cyan
& $msbuild (Join-Path $repo 'ui\GeoDarkUI.vcxproj') "/p:Configuration=$Configuration" /p:Platform=x64 /m /v:minimal
if ($LASTEXITCODE -ne 0) { throw "WinUI 3 编译失败 (exit $LASTEXITCODE)" }

Write-Host "== 4. 组装自包含发布暂存目录 ($stageDir) ==" -ForegroundColor Cyan
if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

# Copy WinUI 3 self-contained output (excluding debug/link artifacts)
$excludeExt = @('.pdb', '.lib', '.exp', '.ilk', '.ipdb', '.iobj', '.winmd', '.xml', '.lastbuildstate')
Get-ChildItem -Path $uiOutDir -Recurse -File | ForEach-Object {
    if ($excludeExt -contains $_.Extension.ToLowerInvariant()) { return }
    $rel = $_.FullName.Substring($uiOutDir.Length).TrimStart('\')
    $dst = Join-Path $stageDir $rel
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dst) | Out-Null
    Copy-Item -LiteralPath $_.FullName -Destination $dst -Force
}

# Copy background daemon, icons, license, and readme
Copy-Item -LiteralPath (Join-Path $buildDir "$Configuration\GeoDark.exe") -Destination (Join-Path $stageDir 'GeoDark.exe') -Force
Copy-Item -LiteralPath (Join-Path $buildDir "$Configuration\GeoDark.Apply.exe") -Destination (Join-Path $stageDir 'GeoDark.Apply.exe') -Force
Copy-Item -LiteralPath (Join-Path $repo 'assets\geodark.ico') -Destination (Join-Path $stageDir 'geodark.ico') -Force
Copy-Item -LiteralPath (Join-Path $repo 'assets\icon.png') -Destination (Join-Path $stageDir 'icon.png') -Force
Copy-Item -LiteralPath (Join-Path $repo 'LICENSE') -Destination (Join-Path $stageDir 'LICENSE') -Force
Copy-Item -LiteralPath (Join-Path $repo 'THIRD_PARTY_NOTICES.md') -Destination (Join-Path $stageDir 'THIRD_PARTY_NOTICES.md') -Force
if (Test-Path (Join-Path $repo 'README.md')) {
    Copy-Item -LiteralPath (Join-Path $repo 'README.md') -Destination (Join-Path $stageDir 'README.md') -Force
}
$brandSource = Join-Path $repo 'ui\Assets\Brand'
$brandDestination = Join-Path $stageDir 'Assets\Brand'
New-Item -ItemType Directory -Force -Path $brandDestination | Out-Null
Copy-Item -Path (Join-Path $brandSource '*') -Destination $brandDestination -Force

# Generate unified resources.pri for WinUI 3 unpackaged XAML resource resolution
$makepri = Find-MakePri
$priWork = Join-Path $buildDir 'pri_src'
if (Test-Path $priWork) { Remove-Item -Recurse -Force $priWork }
New-Item -ItemType Directory -Force -Path $priWork | Out-Null
foreach ($priInput in @('App.xbf', 'MainWindow.xbf', 'Microsoft.UI.pri', 'Microsoft.UI.Xaml.Controls.pri', 'Microsoft.WindowsAppRuntime.pri')) {
    $srcFile = Join-Path $stageDir $priInput
    if (Test-Path $srcFile) {
        Copy-Item -LiteralPath $srcFile -Destination (Join-Path $priWork $priInput) -Force
    }
}
$priCfg = Join-Path $buildDir 'priconfig.xml'
& $makepri createconfig /cf $priCfg /dq zh-CN /pv 10.0.0 /o | Out-Null
# Disable language splitting so a single self-contained resources.pri is produced
[xml]$cfgXml = Get-Content -LiteralPath $priCfg -Raw -Encoding UTF8
$packagingNode = $cfgXml.SelectSingleNode('//packaging')
if ($packagingNode) { $null = $packagingNode.ParentNode.RemoveChild($packagingNode) }
$cfgXml.Save($priCfg)
& $makepri new /pr $priWork /cf $priCfg /in GeoDarkUI /of (Join-Path $stageDir 'resources.pri') /o | Out-Null
if ($LASTEXITCODE -ne 0 -or -not (Test-Path (Join-Path $stageDir 'resources.pri'))) {
    throw "生成 resources.pri 失败 (exit $LASTEXITCODE)"
}

$stageFiles = Get-ChildItem -Path $stageDir -Recurse -File
$stageBytes = ($stageFiles | Measure-Object Length -Sum).Sum
Write-Host ("   暂存完成：{0} 个文件，共 {1:N2} MB" -f $stageFiles.Count, ($stageBytes / 1MB)) -ForegroundColor Green

if (-not $SkipInstaller) {
    Write-Host "== 5. 使用 Inno Setup 打包安装程序 ($version) ==" -ForegroundColor Cyan
    $iscc = Find-ISCC
    $iss = Join-Path $repo 'installer\GeoDark.iss'
    & $iscc "/DMyAppVersion=$version" $iss
    if ($LASTEXITCODE -ne 0) { throw "Inno Setup 打包失败 (exit $LASTEXITCODE)" }

    $setupExe = Join-Path $repo 'dist\GeoDark-x64-setup.exe'
    if (-not (Test-Path $setupExe)) { throw "未找到生成的安装包: $setupExe" }
    $hash = (Get-FileHash -LiteralPath $setupExe -Algorithm SHA256).Hash
    $sizeMB = (Get-Item -LiteralPath $setupExe).Length / 1MB
    Set-Content -LiteralPath "$setupExe.sha256" -Value "$hash  $(Split-Path -Leaf $setupExe)" -Encoding ASCII
    Write-Host ("   安装包已生成: {0} ({1:N2} MB)" -f $setupExe, $sizeMB) -ForegroundColor Green
    Write-Host "   SHA-256: $hash" -ForegroundColor Green
}

Write-Host "== 全部构建步骤完成 ==" -ForegroundColor Green
