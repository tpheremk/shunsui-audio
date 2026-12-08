param(
    [string[]] $BundlePath = @((Join-Path $PSScriptRoot 'Shunsui Audio.vst3'), (Join-Path $PSScriptRoot 'Shunsui Audio FX.vst3')),
    [string] $YtDlpPath,
    [switch] $PerUser
)

$ErrorActionPreference = 'Stop'
foreach ($bundle in $BundlePath) {
    $name = Split-Path -Leaf $bundle
    if ($name -notin @('Shunsui Audio.vst3', 'Shunsui Audio FX.vst3') -or
        !(Test-Path -LiteralPath (Join-Path $bundle "Contents\x86_64-win\$name") -PathType Leaf) -or
        !(Test-Path -LiteralPath (Join-Path $bundle 'Contents\Resources\download.mjs') -PathType Leaf) -or
        !(Test-Path -LiteralPath (Join-Path $bundle 'Contents\Resources\analysis.mjs') -PathType Leaf)) {
        throw "Dossier VST3 incomplet : $bundle"
    }
}

$node = (Get-Command node.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source
$ffmpeg = (Get-Command ffmpeg.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1).Source
if (!$node -or !$ffmpeg) {
    throw 'Installe Node.js (version 22 ou plus récente) et FFmpeg dans PATH, puis relance Installer.ps1.'
}
$nodeVersion = & $node --version
if ($nodeVersion -notmatch '^v(\d+)\.' -or [int] $Matches[1] -lt 22) {
    throw 'Shunsui Audio nécessite Node.js 22 ou plus récent.'
}

$dataFolder = Join-Path $env:LOCALAPPDATA 'Shunsui Audio'
$toolsFolder = Join-Path $dataFolder 'Tools'
New-Item -ItemType Directory -Force -Path $dataFolder, $toolsFolder | Out-Null
$downloader = Join-Path $toolsFolder 'yt-dlp.exe'
$expected = 'AC8ABEF21E2C2A6A341CFF7969B05497AAD40390B22BEB5AB1BD1CDCF8792DF5'
if (!(Test-Path -LiteralPath $downloader) -or (Get-FileHash -LiteralPath $downloader).Hash -ne $expected) {
    $incoming = Join-Path $toolsFolder 'yt-dlp.download'
    try {
        $legacyDownloader = Join-Path $env:LOCALAPPDATA 'Audio Link\Tools\yt-dlp.exe'
        if ($YtDlpPath) { Copy-Item -LiteralPath $YtDlpPath -Destination $incoming -Force }
        elseif ((Test-Path -LiteralPath $legacyDownloader -PathType Leaf) -and (Get-FileHash -LiteralPath $legacyDownloader).Hash -eq $expected) {
            Copy-Item -LiteralPath $legacyDownloader -Destination $incoming -Force
        }
        else {
            Invoke-WebRequest -UseBasicParsing 'https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.06/yt-dlp.exe' -OutFile $incoming
        }
        if ((Get-FileHash -LiteralPath $incoming).Hash -ne $expected) { throw 'Vérification SHA-256 de yt-dlp échouée.' }
        Move-Item -LiteralPath $incoming -Destination $downloader -Force
    } finally {
        if (Test-Path -LiteralPath $incoming) { Remove-Item -LiteralPath $incoming -Force }
    }
}

$configuration = @{ node = $node; ffmpeg = $ffmpeg; ytDlp = $downloader } | ConvertTo-Json
[IO.File]::WriteAllText((Join-Path $dataFolder 'tools.json'), $configuration, [Text.UTF8Encoding]::new($false))

$userVst3 = Join-Path $env:LOCALAPPDATA 'Programs\Common\VST3'
$systemVst3 = Join-Path $env:CommonProgramFiles 'VST3'
$destination = if ($PerUser) { $userVst3 } else { $systemVst3 }
try {
    New-Item -ItemType Directory -Force -Path (Join-Path $destination (Split-Path -Leaf $BundlePath[0])) | Out-Null
} catch [UnauthorizedAccessException] {
    if ($PerUser) { throw }
    $destination = $userVst3
    New-Item -ItemType Directory -Force -Path $destination | Out-Null
}

foreach ($bundle in $BundlePath) {
    $target = Join-Path $destination (Split-Path -Leaf $bundle)
    New-Item -ItemType Directory -Force -Path $target | Out-Null
    Get-ChildItem -LiteralPath $bundle -Force | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $target -Recurse -Force
    }
    Write-Output "VST3 installé : $target"
}

if ($BundlePath | Where-Object { (Split-Path -Leaf $_) -eq 'Shunsui Audio.vst3' }) {
    foreach ($vstDirectory in @($systemVst3, $userVst3)) {
        $legacy = Join-Path $vstDirectory 'Audio Link.vst3'
        if (!(Test-Path -LiteralPath $legacy -PathType Container)) { continue }
        $legacySource = (Resolve-Path -LiteralPath $legacy).ProviderPath
        $backupDirectory = Join-Path $dataFolder ('Backup\' + [guid]::NewGuid().ToString())
        $backup = Join-Path $backupDirectory 'Audio Link.vst3'
        if ($legacySource -ne [IO.Path]::GetFullPath($legacy) -or
            !$backup.StartsWith([IO.Path]::GetFullPath($dataFolder) + '\Backup\', [StringComparison]::OrdinalIgnoreCase)) {
            throw 'Impossible de vérifier le chemin de sauvegarde de Audio Link.'
        }
        try {
            New-Item -ItemType Directory -Force -Path $backupDirectory | Out-Null
            Move-Item -LiteralPath $legacySource -Destination $backup
            Write-Output "Ancien VST3 sauvegardé : $backup"
        } catch {
            Write-Warning "Audio Link est encore présent dans $vstDirectory. Ferme FL Studio puis relance l’installateur pour le sauvegarder."
        }
    }
}
