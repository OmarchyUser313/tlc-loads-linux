param(
    [Parameter(Mandatory = $true)] [string] $QtDir,
    [string] $BuildDir = "build-win",
    [string] $OutDir = "dist",
    [string] $Config = "Release"
)

$ErrorActionPreference = "Stop"

function Assert-NoReparsePath {
    param(
        [Parameter(Mandatory = $true)] [string] $FullPath,
        [Parameter(Mandatory = $true)] [string] $Label
    )
    $current = $FullPath
    while (-not [string]::IsNullOrEmpty($current)) {
        try {
            $item = Get-Item -LiteralPath $current -Force -ErrorAction Stop
        }
        catch [System.Management.Automation.ItemNotFoundException] {
            $item = $null
        }
        catch [System.IO.FileNotFoundException] {
            $item = $null
        }
        catch [System.IO.DirectoryNotFoundException] {
            $item = $null
        }
        catch {
            throw "Path validation failed for ${Label}: cannot inspect $current : $($_.Exception.Message)"
        }
        if ($null -ne $item) {
            if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Path validation failed for ${Label}: reparse point or symlink at $current"
            }
        }
        $parent = [IO.Path]::GetDirectoryName($current)
        if ([string]::IsNullOrEmpty($parent) -or $parent -eq $current) { break }
        $current = $parent
    }
}

$scriptRoot = Split-Path -Parent $PSScriptRoot          # packaging
$Repo = Split-Path -Parent $scriptRoot                  # repository root
if (-not (Test-Path -LiteralPath $Repo -PathType Container)) {
    throw "Path validation failed: repository root does not exist: $Repo"
}
$Repo = [IO.Path]::GetFullPath((Get-Item -LiteralPath $Repo -Force).FullName)
$Repo = $Repo.TrimEnd([char[]]@('\', '/'))
$RepoPrefix = $Repo + [IO.Path]::DirectorySeparatorChar
if (-not (Test-Path -LiteralPath (Join-Path $Repo 'CMakeLists.txt') -PathType Leaf)) {
    throw "Path validation failed: CMakeLists.txt not found under $Repo"
}
Assert-NoReparsePath -FullPath $Repo -Label "repository root"

function Resolve-SafeRepoPath {
    param(
        [Parameter(Mandatory = $true)] [string] $Path,
        [Parameter(Mandatory = $true)] [string] $Label
    )
    if ([string]::IsNullOrWhiteSpace($Path)) {
        throw "Path validation failed for ${Label}: path is empty"
    }
    if ($Path -match '(^|[\\/])\.\.([\\/]|$)') {
        throw "Path validation failed for ${Label}: '..' traversal is not allowed"
    }
    if ($Path -match '(^|[\\/])\.([\\/]|$)') {
        throw "Path validation failed for ${Label}: '.' segments are not allowed"
    }
    $candidate = if ([IO.Path]::IsPathRooted($Path)) {
        $Path
    } else {
        Join-Path $Repo $Path
    }
    $full = [IO.Path]::GetFullPath($candidate)
    $root = [IO.Path]::GetPathRoot($full)
    if ([string]::IsNullOrEmpty($root) -or
        $full.Equals($root, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Path validation failed for ${Label}: drive/filesystem root is not allowed"
    }
    # Normalize trailing separators only after rejecting the filesystem root.
    $full = $full.TrimEnd([char[]]@('\', '/'))
    if ([string]::IsNullOrEmpty($full)) {
        throw "Path validation failed for ${Label}: normalized path is empty"
    }
    if ($full.Equals($Repo, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Path validation failed for ${Label}: repository root itself is not allowed"
    }
    if (-not $full.StartsWith($RepoPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Path validation failed for ${Label}: path is outside the repository: $full"
    }
    Assert-NoReparsePath -FullPath $full -Label $Label
    return $full
}

# Resolve the project version from the one CMake project file; never hardcode it.
$CMakeFile = Join-Path $Repo 'CMakeLists.txt'
$cmakeText = Get-Content -LiteralPath $CMakeFile -Raw
$versionMatch = [regex]::Match(
    $cmakeText,
    '(?m)^\s*project\s*\(\s*TlcLoads\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)\b')
if (-not $versionMatch.Success) {
    throw "Version parse failed: could not read 'project(TlcLoads VERSION X.Y.Z)' from $CMakeFile"
}
$Version = $versionMatch.Groups[1].Value

Push-Location $Repo
try {
    if (-not (Test-Path -LiteralPath (Join-Path $QtDir 'bin\windeployqt.exe') -PathType Leaf)) {
        throw "QtDir must contain bin\windeployqt.exe: $QtDir"
    }

    # Validate ALL destructive paths before the first Remove-Item. Relative paths
    # are repository-relative; absolute paths must remain strictly inside $Repo.
    $BuildDir = Resolve-SafeRepoPath -Path $BuildDir -Label "BuildDir"
    $OutDir = Resolve-SafeRepoPath -Path $OutDir -Label "OutDir"
    $ZipName = "tlc-loads-windows-x64-$Version-unsigned.zip"
    $ZipPath = Join-Path $OutDir $ZipName
    $ZipPath = Resolve-SafeRepoPath -Path $ZipPath -Label "ZipPath"
    if (-not ([IO.Path]::GetDirectoryName($ZipPath)).Equals(
            $OutDir, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Path validation failed for ZipPath: parent is not OutDir"
    }

    if (Test-Path -LiteralPath $BuildDir) { Remove-Item -LiteralPath $BuildDir -Recurse -Force }
    if (Test-Path -LiteralPath $OutDir) { Remove-Item -LiteralPath $OutDir -Recurse -Force }
    Assert-NoReparsePath -FullPath $BuildDir -Label "BuildDir after cleanup"
    Assert-NoReparsePath -FullPath $OutDir -Label "OutDir after cleanup"

    cmake -S . -B $BuildDir -G "Visual Studio 17 2022" -A x64 `
        -DCMAKE_PREFIX_PATH="$QtDir" -DCMAKE_BUILD_TYPE=$Config
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

    cmake --build $BuildDir --config $Config --parallel
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed" }

    ctest --test-dir $BuildDir -C $Config --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "CTest failed" }

    $Exe = Join-Path $BuildDir "Release\tlc-loads.exe"
    if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "Missing $Exe" }
    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

    & (Join-Path $QtDir "bin\windeployqt.exe") --release --qmldir src `
        --compiler-runtime --dir $OutDir $Exe
    if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

    Copy-Item -LiteralPath $Exe -Destination (Join-Path $OutDir "tlc-loads.exe") -Force
    Copy-Item -LiteralPath (Join-Path $Repo "geo\NOTICE-GEO.txt") `
        -Destination (Join-Path $OutDir "NOTICE-GEO.txt") -Force
    Copy-Item -LiteralPath (Join-Path $Repo "packaging\windows\README-WINDOWS.txt") `
        -Destination (Join-Path $OutDir "README-WINDOWS.txt") -Force

    $Schannel = Join-Path $OutDir "tls\qschannelbackend.dll"
    if (-not (Test-Path -LiteralPath $Schannel -PathType Leaf)) {
        throw "windeployqt did not produce tls\qschannelbackend.dll; inspect the Qt TLS deployment before shipping"
    }

    if (Test-Path -LiteralPath $ZipPath) { Remove-Item -LiteralPath $ZipPath -Force }
    Compress-Archive -Path (Join-Path $OutDir "*") -DestinationPath $ZipPath -CompressionLevel Optimal
    if (-not (Test-Path -LiteralPath $ZipPath -PathType Leaf)) {
        throw "Compress-Archive did not create $ZipPath"
    }

    $ExeHash = (Get-FileHash -LiteralPath (Join-Path $OutDir "tlc-loads.exe") -Algorithm SHA256).Hash.ToLowerInvariant()
    $ZipHash = (Get-FileHash -LiteralPath $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
    $Manifest = @(
        "$ExeHash  tlc-loads.exe"
        "$ZipHash  $ZipName"
    )
    $Manifest | Set-Content -Encoding ascii (Join-Path $OutDir "SHA256SUMS.txt")
    Write-Host "Version: $Version"
    Write-Host "Windows portable zip: $ZipPath"
    Write-Host "SHA-256 exe: $ExeHash"
    Write-Host "SHA-256 zip: $ZipHash"
}
finally {
    Pop-Location
}
