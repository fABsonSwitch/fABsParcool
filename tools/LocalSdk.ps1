# Dot-source in a Visual Studio x64 developer shell. Reads a preinstalled SDK cache.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$ToolRoot, [ValidateSet("client","server")][string]$Side = "client")

function Resolve-ParcoolSdkFile([string]$Pattern) {
    $found = @(Get-Item -Path $Pattern -ErrorAction Stop)
    if ($found.Count -ne 1) { throw "Expected one SDK match for $Pattern" }
    return $found[0].FullName
}

function Initialize-ParcoolSdk([string]$Root, [string]$Side) {
    $ErrorActionPreference = 'Stop'
    $rootPath = (Resolve-Path -LiteralPath $Root).Path
    $pkg = "$rootPath/xg/.xmake/packages"
    $manifest = @(Get-ChildItem -Path "$pkg/l/levilamina/26.60.14/*/manifest.txt" -File |
        Where-Object { (Get-Content $_.FullName -Raw).Contains(('target_type = "' + $Side + '"')) })
    if ($manifest.Count -ne 1) { throw "Expected one LeviLamina 26.60.14 $Side SDK" }
    $loader = $manifest[0].DirectoryName
    $rules = Split-Path -Parent (Resolve-ParcoolSdkFile "$pkg/l/levibuildscript/0.6.1/*/rules/modpacker.lua")
    $runtimeBin = Split-Path -Parent (Resolve-ParcoolSdkFile "$pkg/b/bedrockdata/$(if ($Side -eq "client") {"v26.60.5-client.22"} else {"v26.60.6-server.21"})/*/bin/bedrock_runtime_data")
    $prelink = Split-Path -Parent (Resolve-ParcoolSdkFile "$pkg/p/prelink/v0.8.8/*/bin/prelink.exe")
    $compiler = Split-Path -Parent (Resolve-ParcoolSdkFile "$rootPath/llvm/bin/clang-cl.exe")
    $xmake = Split-Path -Parent (Resolve-ParcoolSdkFile "$rootPath/xmake/xmake/xmake.exe")
    $pc = Get-Content -LiteralPath "$loader/lib/pkgconfig/levilamina.pc" -Raw
    $lua = foreach ($token in ($pc -split '\s+')) {
        if ($token -cnotmatch '^-(I|L|l|D)(.+)$') { continue }
        $kind = $Matches[1]
        $arg = $Matches[2].Replace('${includedir}', "$loader/include").Replace('${libdir}', "$loader/lib") -replace '^.*?/packages/', "$pkg/"
        $operation = switch -CaseSensitive ($kind) {
            "I" { "add_sysincludedirs" }
            "L" { "add_linkdirs" }
            "l" { "add_links" }
            "D" { "add_defines" }
        }
        "$operation([[$arg]])"
    }
    if ($lua -notcontains "add_defines([[LL_PLAT_$(if ($Side -eq 'client') {'C'} else {'S'})]])" -or $lua -notcontains 'add_links([[LeviLamina]])') {
        throw "Missing LeviLamina $Side flags"
    }
    $work = [IO.Path]::GetFullPath("$PSScriptRoot/../build")
    $sdk = "$work/sdk"
    New-Item -ItemType Directory -Path $sdk -Force | Out-Null
    Copy-Item -LiteralPath "$rules/linkrule.lua" -Destination "$sdk/linkrule.lua" -Force
    $packer = (Get-Content -LiteralPath "$rules/modpacker.lua" -Raw).Replace("@levibuildscript/modpacker", "modpacker")
    [IO.File]::WriteAllText("$sdk/modpacker.lua", $packer)
    [IO.File]::WriteAllLines("$sdk/$Side.lua", [string[]](@('target("fABsParcool")') + $lua))
    $env:PARCOOL_LOCAL_SDK = $sdk
    $env:XMAKE_GLOBALDIR = "$work/global"
    $env:XMAKE_PKG_CACHEDIR = "$work/cache"
    $env:PATH = "$runtimeBin;$prelink;$compiler;$xmake;$env:PATH"
}
Initialize-ParcoolSdk $ToolRoot $Side
