#include "Installation.h"
#include "AppPaths.h"
#include <juce_cryptography/juce_cryptography.h>
#include <array>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>

using namespace juce;

namespace setup
{
namespace
{
const std::array<String, 2> bundleNames { "Shunsui Audio", "Shunsui Audio FX" };

struct Workspace
{
    const File folder;
    bool preserve = false;

    explicit Workspace (const File& parent)
        : folder (parent.getChildFile (".shunsui-setup-" + Uuid().toString())) {}
    ~Workspace() { if (! preserve) folder.deleteRecursively(); }
};

struct Download
{
    const char* url;
    const char* checksum;
};

constexpr Download nodeArm { "https://nodejs.org/dist/v24.23.0/node-v24.23.0-darwin-arm64.tar.gz",
                             "fceeebf57c1f4f18aa6aa92114e60e3a55fa8a31210fffac52a2886b24a957c6" };
constexpr Download nodeIntel { "https://nodejs.org/dist/v24.23.0/node-v24.23.0-darwin-x64.tar.gz",
                               "fea7684ed898b204119a840a8283e7062eb61c5a185c1965996d2ebfc36ef666" };
constexpr Download ffmpegArm { "https://github.com/binmgr/ffmpeg/releases/download/v9.1/ffmpeg-darwin-arm64.tar.gz",
                               "998769eea460fd501057f0fd6f70121b0e8b3a8af81645d5cc0d44b30af2d9a1" };
constexpr Download ffmpegIntel { "https://github.com/binmgr/ffmpeg/releases/download/v9.1/ffmpeg-darwin-amd64.tar.gz",
                                 "4f5fadb134e379cd86a0b914f1101385454a6d715fe1fecc48b99bf28c3038b1" };
constexpr Download downloader { "https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.06/yt-dlp_macos",
                                "4cc85940e10e5d7f8705d1461dba87fda6d9f703fc3ea3de978349c4492c1417" };

File payloadFolder()
{
    return File::getSpecialLocation (File::currentExecutableFile).getParentDirectory().getParentDirectory()
        .getChildFile ("Resources/VST3");
}

bool run (const StringArray& arguments)
{
    ChildProcess process;
    if (! process.start (arguments, 0)) return false;
    if (! process.waitForProcessToFinish (30000)) { process.kill(); return false; }
    return process.getExitCode() == 0;
}

bool move (const File& from, const File& to)
{
    return std::rename (from.getFullPathName().toRawUTF8(), to.getFullPathName().toRawUTF8()) == 0;
}

bool executable (const File& file)
{
    return file.existsAsFile() && ! file.isSymbolicLink() && access (file.getFullPathName().toRawUTF8(), X_OK) == 0;
}

bool enableExecution (const File& file)
{
    return file.existsAsFile() && ! file.isSymbolicLink() && chmod (file.getFullPathName().toRawUTF8(), 0755) == 0;
}

bool appleSilicon()
{
    int arm = 0;
    size_t size = sizeof (arm);
    return sysctlbyname ("hw.optional.arm64", &arm, &size, nullptr, 0) == 0 && arm != 0;
}

bool fetch (const Download& source, const File& file)
{
    int code = 0;
    auto input = URL (source.url).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
        .withConnectionTimeoutMs (20000).withNumRedirectsToFollow (6).withStatusCode (&code));
    if (! input || code != 200)
        return false;

    {
        FileOutputStream output (file);
        if (! output.openedOk()) return false;
        // A byte beyond the limit means the response exceeded the size of any expected package.
        constexpr int maxBytes = 160 * 1024 * 1024;
        if (output.writeFromInputStream (*input, maxBytes + 1) > maxBytes)
            return false;
        output.flush();
        if (output.getStatus().failed()) return false;
    }
    return SHA256 (file).toHexString() == source.checksum;
}

CopyResult copyFailure()
{
    if (errno == EACCES || errno == EPERM || errno == EROFS) return CopyResult::permission;
    if (errno == EBUSY || errno == ETXTBSY) return CopyResult::busy;
    return CopyResult::disk;
}

String copyMessage (CopyResult error, Language language)
{
    switch (error)
    {
        case CopyResult::payload: return translated (language, "The VST3 bundles are missing from the installer.",
            "Les VST3 sont absents de l’installeur.", "В установщике отсутствуют плагины VST3.");
        case CopyResult::busy: return translated (language, "Close your DAW and try again.",
            "Ferme ton DAW puis réessaie.", "Закройте DAW и попробуйте снова.");
        case CopyResult::permission: return translated (language, "Could not write to your VST3 folder.",
            "Impossible d’écrire dans ton dossier VST3.", "Не удалось записать файлы в папку VST3.");
        case CopyResult::rollback: return translated (language, "The previous plug-ins are in a temporary folder inside VST3.",
            "Les anciens plugins se trouvent dans un dossier temporaire dans VST3.",
            "Предыдущие версии плагинов находятся во временной папке внутри VST3.");
        default: return translated (language, "Could not install the VST3 bundles.",
            "Impossible d’installer les VST3.", "Не удалось установить плагины VST3.");
    }
}
}

File standardVstFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("Audio/Plug-Ins/VST3");
}

bool verifyPayload()
{
    const auto root = payloadFolder();
    for (const auto& name : bundleNames)
    {
        const auto contents = root.getChildFile (name + ".vst3/Contents");
        if (! executable (contents.getChildFile ("MacOS/" + name))
            || ! contents.getChildFile ("Info.plist").existsAsFile())
            return false;
        for (const auto* resource : { "download.mjs", "analysis.mjs", "moduleinfo.json" })
            if (! contents.getChildFile (String ("Resources/") + resource).existsAsFile())
                return false;
        const auto beatnet = contents.getChildFile ("Resources/BeatNet");
        for (const auto* resource : { "engine.mjs", "beatnet.onnx", "beatnet-data.json", "fft.cjs", "ort.wasm.min.mjs",
                                     "ort-wasm-simd-threaded.mjs", "ort-wasm-simd-threaded.wasm", "audio.mjs",
                                     "soxr-resampler.cjs", "soxr-utils.cjs", "soxr-wasm.cjs", "soxr_wasm.wasm" })
            if (! beatnet.getChildFile (resource).existsAsFile())
                return false;
    }
    return true;
}

CopyResult installBundles (const File& destination)
{
    InterProcessLock lock ("Shunsui Audio VST3 installation");
    if (! lock.enter (0)) return CopyResult::busy;
    if (! verifyPayload()) return CopyResult::payload;
    if (! destination.createDirectory().wasOk()) return CopyResult::permission;
    Workspace working (destination);
    const auto staging = working.folder.getChildFile ("incoming");
    const auto backups = working.folder.getChildFile ("previous");
    if (! staging.createDirectory().wasOk() || ! backups.createDirectory().wasOk())
        return CopyResult::permission;

    for (const auto& name : bundleNames)
    {
        const auto bundle = name + ".vst3";
        const auto current = destination.getChildFile (bundle);
        if (current.isSymbolicLink() || (current.exists() && ! current.isDirectory()))
            return CopyResult::disk;
        if (! run ({ "/usr/bin/ditto", payloadFolder().getChildFile (bundle).getFullPathName(),
                    staging.getChildFile (bundle).getFullPathName() }))
            return CopyResult::disk;
    }

    std::array<bool, 2> backedUp {}, replaced {};
    for (std::size_t i = 0; i < bundleNames.size(); ++i)
    {
        const auto bundle = bundleNames[i] + ".vst3";
        const auto current = destination.getChildFile (bundle);
        const auto hadPrevious = current.isDirectory();
        if (! hadPrevious || (backedUp[i] = move (current, backups.getChildFile (bundle))))
        {
            replaced[i] = move (staging.getChildFile (bundle), current);
            if (replaced[i]) continue;
        }

        const auto failure = copyFailure();
        bool recovered = true;
        for (std::size_t previous = i + 1; previous-- > 0;)
        {
            const auto rollbackBundle = bundleNames[previous] + ".vst3";
            const auto target = destination.getChildFile (rollbackBundle);
            if (replaced[previous] && ! move (target, staging.getChildFile (rollbackBundle))) recovered = false;
            if (backedUp[previous] && ! move (backups.getChildFile (rollbackBundle), target)) recovered = false;
        }
        working.preserve = ! recovered;
        return recovered ? failure : CopyResult::rollback;
    }
    return CopyResult::success;
}

Result install (Language language, const Progress& update)
{
    InterProcessLock lock ("Shunsui Audio setup");
    if (! lock.enter (0)) return Result::fail (translated (language, "Another setup is already running.",
        "L’installeur est déjà ouvert.", "Установщик уже запущен."));
    if (! verifyPayload()) return Result::fail (copyMessage (CopyResult::payload, language));

    const auto arm = appleSilicon();
    const auto data = shunsui::appDirectory();
    const auto tools = data.getChildFile (arm ? "Tools/mac-arm64" : "Tools/mac-x64");
    const Workspace temporary (data);
    if (! tools.createDirectory().wasOk() || ! temporary.folder.createDirectory().wasOk())
        return Result::fail (translated (language, "Could not create the Shunsui Audio folder.",
            "Impossible de créer le dossier de Shunsui Audio.", "Не удалось создать папку Shunsui Audio."));

    const auto node = tools.getChildFile ("node-24.23.0/bin/node");
    const auto ffmpeg = tools.getChildFile ("ffmpeg-9.1/ffmpeg");
    const auto ffprobe = ffmpeg.getSiblingFile ("ffprobe");
    const auto ytDlp = tools.getChildFile ("yt-dlp-2026.12.06");
    const auto error = [&] (const String& name)
    {
        return Result::fail (translated (language, "Could not download, verify or install ",
            "Téléchargement, vérification ou installation impossible pour ",
            "Не удалось загрузить, проверить или установить ") + name + ".");
    };
    const auto fetching = [&] (float value, const String& name)
    {
        update (value, translated (language, "Downloading ", "Téléchargement de ", "Загрузка ") + name + String::fromUTF8 ("…"));
    };
    const auto unpack = [&] (const Download& source, const File& target, const StringArray& entries,
                              const File& folder)
    {
        StringArray arguments { "/usr/bin/tar", "-xzf", target.getFullPathName(), "-C", folder.getFullPathName() };
        arguments.addArray (entries);
        return folder.createDirectory().wasOk() && fetch (source, target)
            && run (arguments);
    };

    update (0.05f, translated (language, "Checking audio tools…", "Vérification des outils audio…", "Проверка аудиоинструментов…"));
    if (! executable (node))
    {
        fetching (0.08f, "Node.js");
        const String nodeRoot = arm ? "node-v24.23.0-darwin-arm64" : "node-v24.23.0-darwin-x64";
        const auto archive = temporary.folder.getChildFile ("node.tar.gz");
        const auto unpacked = temporary.folder.getChildFile (nodeRoot);
        if (! unpack (arm ? nodeArm : nodeIntel, archive, { nodeRoot + "/bin/node", nodeRoot + "/LICENSE" }, temporary.folder)
            || ! node.getParentDirectory().createDirectory().wasOk()
            || ! move (unpacked.getChildFile ("LICENSE"), node.getParentDirectory().getParentDirectory().getChildFile ("LICENSE"))
            || ! enableExecution (unpacked.getChildFile ("bin/node"))
            || ! move (unpacked.getChildFile ("bin/node"), node))
            return error ("Node.js");
    }
    if (! executable (ffmpeg) || ! executable (ffprobe))
    {
        fetching (0.33f, "FFmpeg");
        const auto folder = temporary.folder.getChildFile ("ffmpeg");
        const auto candidate = folder.getChildFile ("ffmpeg");
        const auto probe = folder.getChildFile ("ffprobe");
        if (! unpack (arm ? ffmpegArm : ffmpegIntel, temporary.folder.getChildFile ("ffmpeg.tar.gz"), { "ffmpeg", "ffprobe" }, folder)
            || ! ffmpeg.getParentDirectory().createDirectory().wasOk()
            || ! enableExecution (candidate) || ! enableExecution (probe)
            || ! move (probe, ffprobe) || ! move (candidate, ffmpeg))
            return error ("FFmpeg");
    }
    if (! executable (ytDlp))
    {
        fetching (0.63f, "yt-dlp");
        const auto candidate = temporary.folder.getChildFile ("yt-dlp");
        if (! fetch (downloader, candidate) || ! enableExecution (candidate) || ! move (candidate, ytDlp))
            return error ("yt-dlp");
    }

    update (0.88f, translated (language, "Installing the VST3 plug-ins…", "Installation des VST3…", "Установка плагинов VST3…"));
    if (const auto result = installBundles (standardVstFolder()); result != CopyResult::success)
        return Result::fail (copyMessage (result, language));

    DynamicObject::Ptr settings = new DynamicObject();
    settings->setProperty ("node", node.getFullPathName());
    settings->setProperty ("ffmpeg", ffmpeg.getFullPathName());
    settings->setProperty ("ytDlp", ytDlp.getFullPathName());
    if (! data.getChildFile ("tools.json").replaceWithText (JSON::toString (var (settings.get()))))
        return Result::fail (translated (language, "Could not save the audio tool paths.",
            "Impossible d’enregistrer les chemins des outils audio.", "Не удалось сохранить пути к аудиоинструментам."));
    return Result::ok();
}
}
