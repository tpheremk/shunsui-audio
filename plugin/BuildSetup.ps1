param([string] $BuildDir = (Join-Path $PSScriptRoot 'build'))

$ErrorActionPreference = 'Stop'
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$setup = Get-Item -LiteralPath (Join-Path $BuildDir 'ShunsuiSetup_artefacts\Release\Shunsui Audio Setup.exe')
$version = '{0}.{1}.{2}' -f $setup.VersionInfo.ProductMajorPart, $setup.VersionInfo.ProductMinorPart, $setup.VersionInfo.ProductBuildPart
$bundles = [ordered]@{
    'Shunsui Audio.vst3' = 'ShunsuiAudio_artefacts'
    'Shunsui Audio FX.vst3' = 'ShunsuiAudioFX_artefacts'
}

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
if (-not ('ShunsuiSetupResource' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class ShunsuiSetupResource
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr BeginUpdateResource(string file, bool deleteExisting);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool UpdateResource(IntPtr update, IntPtr type, IntPtr name, ushort language, byte[] data, uint length);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool EndUpdateResource(IntPtr update, bool discard);

    public static void Write(string file, byte[] payload)
    {
        var update = BeginUpdateResource(file, false);
        if (update == IntPtr.Zero)
            throw new Win32Exception();

        if (!UpdateResource(update, new IntPtr(10), new IntPtr(201), 0, payload, (uint)payload.Length))
        {
            var error = Marshal.GetLastWin32Error();
            EndUpdateResource(update, true);
            throw new Win32Exception(error);
        }

        if (!EndUpdateResource(update, false))
            throw new Win32Exception();
    }
}
'@
}

$dist = (New-Item -ItemType Directory -Force -Path (Join-Path $PSScriptRoot 'dist')).FullName
$destination = Join-Path $dist "Shunsui-Audio-Setup-$version-Windows-x64.exe"
$token = [Guid]::NewGuid().ToString('N')
$archiveFile = Join-Path $dist "setup-$token.zip"
$pendingSetup = Join-Path $dist "setup-$token.exe"

try {
    $archive = [IO.Compression.ZipFile]::Open($archiveFile, [IO.Compression.ZipArchiveMode]::Create)
    try {
        $pluginVersion = $null
        foreach ($name in $bundles.Keys) {
            $bundle = Join-Path $BuildDir "$($bundles[$name])\Release\VST3\$name"
            $metadata = Get-Content -Raw -LiteralPath (Join-Path $bundle 'Contents\Resources\moduleinfo.json')
            $bundleVersion = [regex]::Match($metadata, '"Version"\s*:\s*"([^"]+)"').Groups[1].Value
            if (-not $bundleVersion -or ($pluginVersion -and $bundleVersion -ne $pluginVersion) -or
                $metadata -notmatch '"Vendor"\s*:\s*"tpheremk"') {
                throw "Unexpected version or vendor in $bundle"
            }
            $pluginVersion = $bundleVersion

            $files = @("Contents/x86_64-win/$name")
            foreach ($resource in @('moduleinfo.json', 'download.mjs', 'analysis.mjs', 'Gaegu-LICENSE.txt', 'Neucha-LICENSE.txt')) {
                $files += "Contents/Resources/$resource"
            }
            foreach ($resource in Get-ChildItem -LiteralPath (Join-Path $bundle 'Contents/Resources/BeatNet') -File) {
                $files += "Contents/Resources/BeatNet/$($resource.Name)"
            }
            foreach ($file in $files) {
                $source = Join-Path $bundle $file
                [void] [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                    $archive, $source, "$name/$file", [IO.Compression.CompressionLevel]::Optimal)
            }
        }
    } finally {
        $archive.Dispose()
    }

    Copy-Item -LiteralPath $setup.FullName -Destination $pendingSetup
    [ShunsuiSetupResource]::Write($pendingSetup, [IO.File]::ReadAllBytes($archiveFile))
    $check = Start-Process -FilePath $pendingSetup -ArgumentList '--verify-payload' -Wait -PassThru -WindowStyle Hidden
    if ($check.ExitCode -ne 0) { throw "Setup payload verification failed ($($check.ExitCode))." }

    if ([IO.File]::Exists($destination)) {
        [IO.File]::Replace($pendingSetup, $destination, [NullString]::Value)
    } else {
        [IO.File]::Move($pendingSetup, $destination)
    }
    Get-Item -LiteralPath $destination
} finally {
    Remove-Item -LiteralPath $archiveFile, $pendingSetup -ErrorAction SilentlyContinue
}
