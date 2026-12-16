# 从本脚本的位置定位源码，构建目录可以独立于源文件夹。
param(
    [Parameter(Mandatory=$true)][string]$QtPrefix,
    [Parameter(Mandatory=$true)][string]$MinGWBin,
    [string]$BuildDir = (Join-Path $PSScriptRoot '..\build-release')
)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath "$PSScriptRoot\..").Path
$QtPrefix = (Resolve-Path -LiteralPath $QtPrefix).Path
$MinGWBin = (Resolve-Path -LiteralPath $MinGWBin).Path
$BuildDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)
$oldPath = $env:Path
# 避开本机 CMake 从含中文的当前目录启动时异常退出的问题。所有输出仍写入指定的构建目录。
Push-Location -LiteralPath "$QtPrefix\bin"
try {
    $env:Path = "$MinGWBin;$QtPrefix\bin;$oldPath"
    $compiler = Join-Path $MinGWBin 'c++.exe'
    if (!(Test-Path -LiteralPath $compiler)) { $compiler = Join-Path $MinGWBin 'g++.exe' }
    $options = @('-G','Ninja','-DCMAKE_BUILD_TYPE=Release','-DBUILD_TESTING=ON',
                 "-DCMAKE_CXX_COMPILER=$compiler","-DCMAKE_PREFIX_PATH=$QtPrefix")
    if (Test-Path -LiteralPath "$MinGWBin\ld.bfd.exe") { $options += '-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=bfd' }
    & cmake -S $source -B $BuildDir @options
    if ($LASTEXITCODE) { throw 'CMake configure failed' }
    & cmake --build $BuildDir --parallel 4
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    & ctest --test-dir $BuildDir --output-on-failure
    if ($LASTEXITCODE) { throw 'CTest failed' }
} finally {
    $env:Path = $oldPath
    Pop-Location
}
