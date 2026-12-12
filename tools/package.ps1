#Requires -Version 7.0
param([string]$BuildDirectory = 'build/vs2026-x64')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$build = (Resolve-Path (Join-Path $root $BuildDirectory)).Path
$binary = Get-Item -LiteralPath (Join-Path $build 'Release/fuck_onedrive.exe')
$version = $binary.VersionInfo.ProductVersion
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw "Missing executable version" }
if ($env:GITHUB_REF_TYPE -eq 'tag' -and $env:GITHUB_REF_NAME -ne "v$version") {
    throw "The executable version does not match the Git tag."
}
$name = "Fuck-OneDrive-v$version-windows-x64"
$dist = Join-Path $root 'dist'
$stage = Join-Path $build ('package-' + [guid]::NewGuid().ToString('N'))
$target = Join-Path $stage $name
$licenses = Join-Path $target 'licenses'
$docs = Join-Path $target 'docs'
New-Item -ItemType Directory -Path $dist,$licenses,$docs -Force | Out-Null
Copy-Item -LiteralPath $binary.FullName -Destination $target
foreach ($file in 'README.md','AUDIT.md','LICENSE') {
    Copy-Item -LiteralPath (Join-Path $root $file) -Destination $target
}
foreach ($image in 'overview.png','files.png') {
    Copy-Item -LiteralPath (Join-Path $root "docs/$image") -Destination $docs
}
Copy-Item -LiteralPath (Join-Path $build '_deps/glfw-src/LICENSE.md') -Destination (Join-Path $licenses 'glfw.md')
Copy-Item -LiteralPath (Join-Path $build '_deps/imgui-src/LICENSE.txt') -Destination (Join-Path $licenses 'imgui.txt')
Copy-Item -LiteralPath (Join-Path $build '_deps/nlohmann_json-src/LICENSE.MIT') -Destination (Join-Path $licenses 'nlohmann-json.txt')
$zip = Join-Path $dist "$name.zip"
Compress-Archive -LiteralPath $target -DestinationPath $zip -CompressionLevel Optimal -Force
$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
Set-Content -LiteralPath (Join-Path $dist "$name.sha256") -Value "$hash  $name.zip" -Encoding ascii
Write-Output "$name.zip  $hash"
