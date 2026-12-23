[CmdletBinding()]
param(
    [string]$OutputDir,           # 可选：显式指定发布目录（绝对路径）。未指定时使用默认 $ReleaseDirName
    [switch]$VerboseLog,         # 开启详细日志（显示外部命令输出）
    [ValidateSet("local", "appdata")]
    [string]$DataRoot = "local"  # 数据根目录: local=默认(应用目录/当前目录), appdata=%LOCALAPPDATA%\<appId>\(MSIX/发布)
)

# ==========================================================
# ★ 用户配置区（所有需要修改的路径集中在此）★
# ==========================================================
$WorkingDirectory    = "C:\Users\shaog\Desktop\mycpp\QT"
$ToolchainDir        = "C:\Qt\6.11.2\msvc2022_64"    # 直接指定 Qt 工具链
$BuildToolsRoot      = "C:\BuildTools"                # MSVC 构建工具根目录
$ProjectFile         = "..\QT.pro"
$ExeName             = "QT.exe"
 $PluginPro           = "..\plugin\migrate_legacy\migrate.pro"   # 格式插件 (迁移 DLL, 独立构建后部署 format_plugins\)
 $PluginName          = "mb_format_migrate.dll"
	$ReleaseDirName      = "..\QT-rele"                  # 默认发布目录（相对工作目录）
	# libzstd.dll: 记录压缩依赖 (ZstdLoader 运行时动态加载, windeployqt 不随附, 需手动拷进发布目录)
	$LibZStdName         = "libzstd.dll"
	$LibZStdCandidates   = @(
	    "E:\Appk\msys64\ucrt64\bin\libzstd.dll"                 # MSYS2 ucrt64 (当前实际所在)
	    "E:\Appk\msys64\mingw64\bin\libzstd.dll"                # MSYS2 mingw64
	    (Join-Path $ToolchainDir "bin\libzstd.dll")             # Qt 工具链随附 (若将来提供)
	)
# ==========================================================

# 辅助函数
function Write-ErrorMsg {
    param([string]$Message)
    Write-Host "[错误] $Message" -ForegroundColor Red
    exit 1
}

function Invoke-Silent {
    param(
        [scriptblock]$ScriptBlock,
        [string]$ErrorMessage = "命令执行失败"
    )
    if ($VerboseLog) {
        & $ScriptBlock
        if ($LASTEXITCODE -ne 0) { Write-ErrorMsg "$ErrorMessage (退出代码: $LASTEXITCODE)" }
    } else {
        & $ScriptBlock 2>&1 | Out-Null
        if ($LASTEXITCODE -ne 0) { Write-ErrorMsg "$ErrorMessage (退出代码: $LASTEXITCODE)" }
    }
}

Set-Location -Path $WorkingDirectory

# ==========================================================
# 1. 从固定路径推导 Qt 路径
# ==========================================================
if (-not (Test-Path "$ToolchainDir\bin\qmake.exe")) { Write-ErrorMsg "未找到 qmake.exe，请检查 $ToolchainDir" }

$QtBinDir = Join-Path $ToolchainDir "bin"
$QtPluginsDir = Join-Path $ToolchainDir "plugins"
$QtVersionDir = Split-Path $ToolchainDir -Parent
$QtRootDir = Split-Path $QtVersionDir -Parent

$toolchainName = (Split-Path $ToolchainDir -Leaf)
$isMingwToolchain = $toolchainName -match "mingw|llvm"

# ==========================================================
# 2. 初始化构建环境
# ==========================================================
if (-not $isMingwToolchain) {
    $devcmdPath = Join-Path $BuildToolsRoot "devcmd.ps1"
    if (Test-Path $devcmdPath) {
        if ($VerboseLog) { & $devcmdPath -InstallPath $BuildToolsRoot } else { & $devcmdPath -InstallPath $BuildToolsRoot 2>&1 | Out-Null }
    } else {
        $vcvarsPath = Join-Path $BuildToolsRoot "VC\Auxiliary\Build\vcvars64.bat"
        if (Test-Path $vcvarsPath) {
            $tempBat = [System.IO.Path]::GetTempFileName() + ".bat"
            @"
@echo off
call "$vcvarsPath"
set
"@ | Out-File -FilePath $tempBat -Encoding ASCII
            $output = cmd /c $tempBat
            Remove-Item $tempBat
            $output -split "`r`n" | ForEach-Object {
                if ($_ -match '^([^=]+)=(.*)$') {
                    [Environment]::SetEnvironmentVariable($matches[1], $matches[2], 'Process')
                }
            }
        } else {
            Write-ErrorMsg "未找到 devcmd.ps1 或 vcvars64.bat，请确保已安装 MSVC 构建工具。"
        }
    }
}

# 设置 PATH
if (-not ($env:PATH -split ';' -contains $QtBinDir)) {
    $env:PATH = "$QtBinDir;$env:PATH"
}
if ($isMingwToolchain) {
    $MinGWBinDir = $null
    $toolsDir = Join-Path $QtRootDir "Tools"
    if (Test-Path $toolsDir) {
        $mingwDirs = Get-ChildItem -Path $toolsDir -Directory | Where-Object { $_.Name -match "mingw" }
        foreach ($dir in $mingwDirs) {
            $binPath = Join-Path $dir.FullName "bin"
            if (Test-Path "$binPath\mingw32-make.exe") { $MinGWBinDir = $binPath; break }
        }
    }
    if ($MinGWBinDir -and (-not ($env:PATH -split ';' -contains $MinGWBinDir))) {
        $env:PATH = "$MinGWBinDir;$env:PATH"
    }
}

# ==========================================================
# 3. 配置（确定发布目录）
# ==========================================================
$BuildDir = "build_release"

if ($OutputDir) {
    $ReleaseDir = $OutputDir   # 使用用户指定的绝对路径
} else {
    $ReleaseDir = Join-Path (Get-Location) $ReleaseDirName  # 默认相对路径
}
Write-Host "[信息] 发布目录: $ReleaseDir" -ForegroundColor Cyan

# ==========================================================
# 4. 清理旧产物
# ==========================================================
if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir -ErrorAction SilentlyContinue }
if (Test-Path $ReleaseDir) {
    # 清理时保留评测记录目录与便携配置, 避免部署覆盖用户的评测记录
    Get-ChildItem -Path $ReleaseDir -Force | Where-Object { $_.Name -ne 'testresult' -and $_.Name -ne 'kjudger_config.json' } | Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
}

# ==========================================================
# 5. 构建
# ==========================================================
New-Item -ItemType Directory -Path $BuildDir | Out-Null
Push-Location $BuildDir
try {
    $qmakeArgs = @($ProjectFile, "CONFIG+=release", "CONFIG+=qtquickcompiler", "DATA_ROOT=$DataRoot")
    Write-Host "[信息] 数据根目录: $DataRoot" -ForegroundColor Cyan
    Invoke-Silent -ScriptBlock { & $QtBinDir\qmake @qmakeArgs } -ErrorMessage "qmake 失败"
    if ($isMingwToolchain) {
        Invoke-Silent -ScriptBlock { & mingw32-make -j4 } -ErrorMessage "mingw32-make 失败"
    } else {
        $jomPath = Join-Path $QtBinDir "jom.exe"
        $nmakePath = (Get-Command nmake -ErrorAction SilentlyContinue).Source
        if (Test-Path $jomPath) {
            Invoke-Silent -ScriptBlock { & $jomPath /J4 } -ErrorMessage "jom 失败"
        } elseif ($nmakePath) {
            Invoke-Silent -ScriptBlock { & $nmakePath } -ErrorMessage "nmake 失败"
        } else {
            Write-ErrorMsg "未找到 nmake 或 jom。"
        }
    }
    $ExePath = Join-Path (Get-Location) "release\$ExeName"
    if (-not (Test-Path $ExePath)) { Write-ErrorMsg "未找到可执行文件: $ExePath" }
} finally {
    Pop-Location
}

# ==========================================================
# 6. 部署
# ==========================================================
New-Item -ItemType Directory -Path $ReleaseDir -Force | Out-Null
Copy-Item -Path $ExePath -Destination $ReleaseDir -Force

Push-Location $ReleaseDir
try {
    if ($VerboseLog) {
        & "$QtBinDir\windeployqt.exe" $ExeName --release --compiler-runtime -no-translations --dir .
        if ($LASTEXITCODE -ne 0) { Write-ErrorMsg "windeployqt 执行失败" }
    } else {
        $output = & "$QtBinDir\windeployqt.exe" $ExeName --release --compiler-runtime -no-translations --dir . 2>&1
        if ($LASTEXITCODE -ne 0) {
            # 备用方案：仅当 windeployqt 失败时尝试手动复制
            $qtDlls = @("Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll", "Qt6Network.dll", "Qt6Qml.dll", "Qt6Quick.dll")
            foreach ($dll in $qtDlls) {
                $src = Join-Path $QtBinDir $dll
                if (Test-Path $src) { Copy-Item -Path $src -Destination $ReleaseDir -Force }
            }
            $platformSrc = Join-Path $QtPluginsDir "platforms\qwindows.dll"
            $platformDest = Join-Path $ReleaseDir "platforms\qwindows.dll"
            if (Test-Path $platformSrc) {
                New-Item -ItemType Directory -Path (Split-Path $platformDest -Parent) -Force | Out-Null
                Copy-Item -Path $platformSrc -Destination $platformDest -Force
            }
            if ($isMingwToolchain -and $MinGWBinDir) {
                $mingwDlls = @("libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll")
                foreach ($dll in $mingwDlls) {
                    $src = Join-Path $MinGWBinDir $dll
                    if (Test-Path $src) { Copy-Item -Path $src -Destination $ReleaseDir -Force }
                }
            }
        }
    }
    # 复制 libzstd.dll 进发布目录 (ZstdLoader 优先从 applicationDirPath() 命中, 不再依赖用户 PATH)
    $zstdSrc = $LibZStdCandidates | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if ($zstdSrc) {
        Copy-Item -Path $zstdSrc -Destination (Join-Path $ReleaseDir $LibZStdName) -Force
        Write-Host "[信息] 已复制 $zstdSrc -> $ReleaseDir\$LibZStdName" -ForegroundColor Cyan
    } else {
        Write-Host "[警告] 未找到 $LibZStdName (候选路径均不存在), 记录将不压缩为 .zstd" -ForegroundColor Yellow
    }

    # 复制内置 testlib.h 进发布目录 (checker 编译 -I 应用目录; 全局设置可指定自定义头目录覆盖)
    $testlibSrc = Join-Path $WorkingDirectory "third_party\testlib\testlib.h"
    if (Test-Path $testlibSrc) {
        Copy-Item -Path $testlibSrc -Destination (Join-Path $ReleaseDir "testlib.h") -Force
        Write-Host "[信息] 已复制 testlib.h -> $ReleaseDir" -ForegroundColor Cyan
    } else {
        Write-Host "[警告] 未找到 third_party\testlib\testlib.h, testlib checker 将不可用" -ForegroundColor Yellow
    }

    # 构建并部署迁移插件 (format_plugins\mb_format_migrate.dll; 主机仅加载该已知插件)
    $pluginBuildDir = Join-Path $WorkingDirectory "build_plugin"
    if (Test-Path $pluginBuildDir) { Remove-Item -Recurse -Force $pluginBuildDir -ErrorAction SilentlyContinue }
    New-Item -ItemType Directory -Path $pluginBuildDir | Out-Null
    Push-Location $pluginBuildDir
    try {
        Invoke-Silent -ScriptBlock { & $QtBinDir\qmake (Join-Path $WorkingDirectory "plugin\migrate_legacy\migrate.pro") "CONFIG+=release" } -ErrorMessage "qmake(插件) 失败"
        $nmakePath2 = (Get-Command nmake -ErrorAction SilentlyContinue).Source
        if ($nmakePath2) {
            Invoke-Silent -ScriptBlock { & $nmakePath2 -f Makefile.Release } -ErrorMessage "nmake(插件) 失败"
        } else {
            Write-ErrorMsg "未找到 nmake。"
        }
        New-Item -ItemType Directory -Force -Path (Join-Path $ReleaseDir "format_plugins") | Out-Null
        Copy-Item -Path (Join-Path $pluginBuildDir "release\$PluginName") -Destination (Join-Path $ReleaseDir "format_plugins\$PluginName") -Force
        Write-Host "[信息] 已部署迁移插件 -> format_plugins\$PluginName" -ForegroundColor Cyan
    } finally {
        Pop-Location
    }
} finally {
    Pop-Location
}

# ==========================================================
# 7. 清理并输出结果
# ==========================================================
if (Test-Path $BuildDir) { Remove-Item -Recurse -Force $BuildDir -ErrorAction SilentlyContinue }

Write-Host "构建与打包完成" -ForegroundColor Green
Write-Host "发布目录: $ReleaseDir" -ForegroundColor Cyan
