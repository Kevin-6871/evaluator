[CmdletBinding()]
param(
    [string]$OutputDir,
    [string]$IdentityPublisher = "CN=Kevin-6871",
    [string]$IdentityName = "MB.Evaluator",
    [string]$Version = "1.0.1.0",
    [switch]$SkipBuild,
    [switch]$VerboseLog
)
$RepoDir = "C:\Users\shaog\Desktop\mycpp\QT"
$ToolchainDir = "C:\Qt\6.11.2\msvc2022_64"  # 与 rele-build.ps1 一致的 MSVC 工具链
$BuildToolsRoot = "C:\BuildTools"
$ReleDir      = Join-Path $RepoDir "agent-use\msix-deploy"   # 可写部署暂存 (沙箱/离线安全, 不依赖 QT-rele)
$MsixDir      = Join-Path $RepoDir "msix"
$StagingDir   = Join-Path $MsixDir "staging"
if (-not $OutputDir) { $OutputDir = Join-Path $MsixDir "out" }
$ExeName = "QT.exe"
function Write-Err { param([string]$m) Write-Host "[错误] $m" -ForegroundColor Red; exit 1 }
function Invoke-Silent {
    param([scriptblock]$sb, [string]$err = "命令执行失败")
    if ($VerboseLog) { & $sb; if ($LASTEXITCODE -ne 0) { Write-Err "$err (退出代码: $LASTEXITCODE)" } }
    else { & $sb 2>&1 | Out-Null; if ($LASTEXITCODE -ne 0) { Write-Err "$err (退出代码: $LASTEXITCODE)" } }
}
Set-Location $RepoDir
if (-not $SkipBuild) {
    $devcmd = Join-Path $BuildToolsRoot "devcmd.ps1"
    if (Test-Path $devcmd) { if ($VerboseLog) { & $devcmd -InstallPath $BuildToolsRoot } else { & $devcmd -InstallPath $BuildToolsRoot 2>&1 | Out-Null } }
    $QtBin = Join-Path $ToolchainDir "bin"
    if (-not (Test-Path (Join-Path $QtBin "qmake.exe"))) { Write-Err "未找到 qmake.exe: $QtBin" }
    if (-not ($env:PATH -split ';' -contains $QtBin)) { $env:PATH = "$QtBin;$env:PATH" }
    $BuildDir = "build_msix"
    if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir }
    New-Item -ItemType Directory -Force $BuildDir | Out-Null
    Push-Location $BuildDir
    try {
        # MSIX 容器内安装目录只读, 数据根固定为 %LOCALAPPDATA%\<appId>\ (DATA_ROOT=appdata 注入 MBOJ_DATA_ROOT_APPDATA 宏)
        Invoke-Silent -sb { & "$QtBin\qmake.exe" ..\QT.pro "CONFIG+=release" "CONFIG+=qtquickcompiler" "DATA_ROOT=appdata" } -err "qmake 失败"
        $jom = Join-Path $QtBin "jom.exe"
        if (Test-Path $jom) { Invoke-Silent -sb { & $jom /J4 } -err "jom 失败" }
        else { $nmake = (Get-Command nmake -ErrorAction SilentlyContinue).Source; if (-not $nmake) { Write-Err "未找到 nmake/jom" }; Invoke-Silent -sb { & $nmake } -err "nmake 失败" }
        $ExePath = Join-Path (Join-Path $RepoDir $BuildDir) "release\$ExeName"
        if (-not (Test-Path $ExePath)) { Write-Err "未找到可执行文件: $ExePath" }
        if (Test-Path $ReleDir) { Remove-Item -Recurse -Force $ReleDir }
        New-Item -ItemType Directory -Force $ReleDir | Out-Null
        Copy-Item $ExePath $ReleDir -Force
    } finally { Pop-Location }
}
$QtBin = Join-Path $ToolchainDir "bin"
Push-Location $ReleDir
try {
    Invoke-Silent -sb { & "$QtBin\windeployqt.exe" $ExeName --release --compiler-runtime -no-translations --dir . } -err "windeployqt 失败"
} finally { Pop-Location }
if (Test-Path $StagingDir) { Remove-Item -Recurse -Force $StagingDir }
New-Item -ItemType Directory -Force $StagingDir | Out-Null
Copy-Item -Path (Join-Path $ReleDir "*") -Destination $StagingDir -Recurse -Force
Copy-Item (Join-Path $MsixDir "package.xml") $StagingDir -Force
Copy-Item (Join-Path $MsixDir "AppxManifest.xml") $StagingDir -Force
New-Item -ItemType Directory -Force (Join-Path $StagingDir "Assets") | Out-Null
Copy-Item (Join-Path $MsixDir "Assets\*.png") (Join-Path $StagingDir "Assets") -Force
$manifest = Join-Path $StagingDir "AppxManifest.xml"
$raw = [xml](Get-Content $manifest -Raw)
$raw.Package.Identity.Name = $IdentityName
$raw.Package.Identity.Publisher = $IdentityPublisher
$raw.Package.Identity.Version = $Version
$raw.Save($manifest)
Write-Host "[信息] Identity: $IdentityName | $IdentityPublisher | $Version" -ForegroundColor Cyan
function Get-MakeAppx {
    $roots = @("C:\Program Files (x86)\Windows Kits\10\bin", "C:\Program Files\Windows Kits\10\bin")
    $cands = foreach ($r in $roots) {
        Get-ChildItem $r -Recurse -Filter "makeappx.exe" -ErrorAction SilentlyContinue |
            Where-Object { $_.Directory.Name -eq "x64" }
    }
    if (-not $cands -or -not $cands.Count) { return $null }
    $pref = $cands | Where-Object { $_.Directory.Parent.Name -eq "10.0.22621.0" } | Select-Object -First 1
    if ($pref) { return $pref }
    return ($cands | Sort-Object { [Version]$_.VersionInfo.ProductVersion } -Descending | Select-Object -First 1)
}
$makeappx = Get-MakeAppx
if (-not $makeappx) { Write-Err "未找到 makeappx.exe (Windows Kits 10 x64)" }
Write-Host "[信息] 使用 makeappx: $($makeappx.FullName) (v$($makeappx.VersionInfo.ProductVersion))" -ForegroundColor Cyan
New-Item -ItemType Directory -Force $OutputDir | Out-Null
$MsixFile = Join-Path $OutputDir ("{0}.msix" -f $IdentityName)
if (Test-Path $MsixFile) { Remove-Item -Force $MsixFile }
Invoke-Silent -sb { & $makeappx.FullName pack /d $StagingDir /p $MsixFile } -err "makeappx pack 失败"
if (Test-Path $MsixFile) {
    $sizeMB = [math]::Round((Get-Item $MsixFile).Length / 1MB, 2)
    Write-Host "[完成] MSIX 已生成: $MsixFile ($sizeMB MB)" -ForegroundColor Green
} else {
    Write-Err "makeappx 未产出 MSIX 文件"
}
if (Test-Path $StagingDir) { Remove-Item -Recurse -Force $StagingDir }
