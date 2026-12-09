#include "Installation.h"
#include "AppPaths.h"
#include <juce_cryptography/juce_cryptography.h>

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <array>

using namespace juce;

namespace setup
{
namespace
{
constexpr int resourceId = 201;
constexpr auto machineArgument = L"--install-vst3";
const std::array<String, 2> bundleNames { "Shunsui Audio.vst3", "Shunsui Audio FX.vst3" };

struct WorkFolder
{
    File parent, folder;
    bool preserve = false, created = false;

    explicit WorkFolder (const File& root)
        : parent (root), folder (root.getChildFile (".shunsui-setup-" + Uuid().toString())) {}

    DWORD create()
    {
        created = CreateDirectoryW (folder.getFullPathName().toWideCharPointer(), nullptr) != FALSE;
        return created ? ERROR_SUCCESS : GetLastError();
    }

    ~WorkFolder()
    {
        if (created && ! preserve && folder.isAChildOf (parent) && folder.getParentDirectory() == parent)
            folder.deleteRecursively();
    }
};

bool isReparsePoint (const File& file)
{
    const auto flags = GetFileAttributesW (file.getFullPathName().toWideCharPointer());
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

struct Payload
{
    static HRSRC resource() { return FindResourceW (nullptr, MAKEINTRESOURCEW (resourceId), MAKEINTRESOURCEW (10)); }
    HRSRC id = resource();
    HGLOBAL contents = id ? LoadResource (nullptr, id) : nullptr;
    MemoryInputStream stream { contents ? LockResource (contents) : nullptr, contents ? SizeofResource (nullptr, id) : 0, false };
    ZipFile archive { stream };
};

StringArray expectedEntries()
{
    StringArray entries;
    for (const auto& bundle : bundleNames)
    {
        entries.add (bundle + "/Contents/x86_64-win/" + bundle);
        for (const auto* resource : { "moduleinfo.json", "download.mjs", "analysis.mjs", "Gaegu-LICENSE.txt", "Neucha-LICENSE.txt" })
            entries.add (bundle + "/Contents/Resources/" + resource);
        for (const auto* resource : { "engine.mjs", "beatnet.onnx", "beatnet-data.json", "fft.cjs", "ort.wasm.min.mjs",
                                     "ort-wasm-simd-threaded.mjs", "ort-wasm-simd-threaded.wasm", "NOTICE.txt",
                                     "BeatNet-LICENSE.txt", "madmom-LICENSE.txt", "fft-LICENSE.txt",
                                     "ONNXRuntime-LICENSE.txt", "ONNXRuntime-ThirdPartyNotices.txt", "audio.mjs",
                                     "soxr-resampler.cjs", "soxr-utils.cjs", "soxr-wasm.cjs", "soxr_wasm.wasm",
                                     "SoXR-LGPL.txt", "SoXR-WASM-LICENSE.txt", "soxr-source.tar.gz" })
            entries.add (bundle + "/Contents/Resources/BeatNet/" + resource);
    }
    return entries;
}

bool validArchive (const ZipFile& archive, const StringArray& entries)
{
    StringArray files;
    for (int i = 0; i < archive.getNumEntries(); ++i)
    {
        const auto* entry = archive.getEntry (i);
        if (entry == nullptr || entry->isSymbolicLink)
            return false;
        if (entry->filename.endsWithChar ('/'))
            continue;
        if (! entries.contains (entry->filename) || files.contains (entry->filename) || entry->uncompressedSize <= 0)
            return false;
        files.add (entry->filename);
    }
    return files.size() == entries.size();
}

bool extract (ZipFile& zip, const String& entryName, const File& output)
{
    const auto* entry = zip.getEntry (entryName);
    if (entry == nullptr || entry->isSymbolicLink || entry->uncompressedSize <= 0
        || ! output.getParentDirectory().createDirectory().wasOk())
        return false;

    const std::unique_ptr<InputStream> input (zip.createStreamForEntry (*entry));
    TemporaryFile temporary (output);
    {
        FileOutputStream stream (temporary.getFile());
        if (! input || ! stream.openedOk()
            || stream.writeFromInputStream (*input, entry->uncompressedSize) != entry->uncompressedSize)
            return false;
        stream.flush();
        if (stream.getStatus().failed()) return false;
    }
    return temporary.overwriteTargetFileWithTemporary();
}

bool move (const File& source, const File& target)
{
    return MoveFileExW (source.getFullPathName().toWideCharPointer(), target.getFullPathName().toWideCharPointer(), MOVEFILE_WRITE_THROUGH) != FALSE;
}

DWORD binaryAccess (const File& path)
{
    const auto handle = CreateFileW (path.getFullPathName().toWideCharPointer(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
    {
        const auto error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? ERROR_SUCCESS : error;
    }
    CloseHandle (handle);
    return ERROR_SUCCESS;
}

CopyResult copyFailure (DWORD error)
{
    if (error == ERROR_ACCESS_DENIED || error == ERROR_PRIVILEGE_NOT_HELD) return CopyResult::permission;
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION || error == ERROR_USER_MAPPED_FILE) return CopyResult::busy;
    return CopyResult::disk;
}

struct Dependency
{
    const char* name;
    const char* url;
    const char* sha256;
};

constexpr Dependency nodeDownload { "Node.js",
    "https://nodejs.org/dist/v24.23.0/node-v24.23.0-win-x64.zip",
    "7f8cb5585b380e593928948c25f94dedea987f5f5a8d51fbbf3b2a1511cc8772" };
constexpr Dependency ffmpegDownload { "FFmpeg",
    "https://github.com/GyanD/codexffmpeg/releases/download/9.0.2/ffmpeg-9.0.2-essentials_build.zip",
    "60f467265b1e312373dbcd92200c2618a74850f98d3d078e94296bb3fa2047ba" };
constexpr Dependency ytDownload { "yt-dlp",
    "https://github.com/yt-dlp/yt-dlp/releases/download/2026.12.06/yt-dlp.exe",
    "ac8abef21e2c2a6a341cff7969b05497aad40390b22beb5ab1bd1cdcf8792df5" };

bool matches (const File& file, const char* sha256)
{
    return file.existsAsFile() && SHA256 (file).toHexString() == sha256;
}

Result download (const Dependency& dependency, const File& target, Language language, const Progress& update, float start, float stop)
{
    const auto message = translated (language, "Downloading ", "Téléchargement de ", "Загрузка ") + dependency.name + String::fromUTF8 ("…");
    update (start, message);
    int status = 0;
    auto input = URL (dependency.url).createInputStream (URL::InputStreamOptions (URL::ParameterHandling::inAddress)
        .withConnectionTimeoutMs (20000).withNumRedirectsToFollow (6).withStatusCode (&status));
    if (! input || status != 200)
        return Result::fail (translated (language, "Could not reach the download server for ", "Serveur de téléchargement injoignable pour ",
                                         "Не удалось подключиться к серверу загрузки ")
                             + dependency.name + ".");

    FileOutputStream output (target);
    if (! output.openedOk())
        return Result::fail (translated (language, "Could not write the download.", "Impossible d’enregistrer le téléchargement.",
                                         "Не удалось сохранить загруженный файл."));

    const auto total = input->getTotalLength();
    std::array<char, 65536> buffer;
    int64 received = 0;
    auto lastUpdate = Time::getMillisecondCounter();
    for (int size = input->read (buffer.data(), static_cast<int> (buffer.size())); size > 0;
         size = input->read (buffer.data(), static_cast<int> (buffer.size())))
    {
        if (! output.write (buffer.data(), static_cast<std::size_t> (size)))
            return Result::fail (translated (language, "Could not write the download.", "Impossible d’enregistrer le téléchargement.",
                                             "Не удалось сохранить загруженный файл."));
        received += size;
        if (received > 200 * 1024 * 1024)
            return Result::fail (translated (language, "The download exceeds its expected size.", "Le téléchargement dépasse la taille prévue.",
                                             "Размер загруженного файла превышает ожидаемый."));
        if (total > 0 && Time::getMillisecondCounter() - lastUpdate > 100)
        {
            lastUpdate = Time::getMillisecondCounter();
            const auto part = jlimit (0.0f, 1.0f, static_cast<float> (received) / static_cast<float> (total));
            update (jmap (part, start, stop), message);
        }
    }
    output.flush();
    if (output.getStatus().failed() || ! matches (target, dependency.sha256))
        return Result::fail (translated (language, "Download verification failed for ", "La vérification du téléchargement a échoué pour ",
                                         "Не удалось проверить загруженный файл ")
                             + dependency.name + ".");
    return Result::ok();
}

File configuredTool (const var& settings, Identifier key)
{
    const auto path = settings.getProperty (key, {}).toString();
    return File::isAbsolutePath (path) ? File (path) : File {};
}

String toolVersion (const File& file, const char* argument)
{
    if (! file.existsAsFile()) return {};
    ChildProcess child;
    if (! child.start (StringArray { file.getFullPathName(), argument })) return {};
    if (! child.waitForProcessToFinish (5000)) { child.kill(); return {}; }
    const auto output = child.readAllProcessOutput().trim();
    return child.getExitCode() == 0 ? output : String {};
}

bool supportedNode (const File& file)
{
    const auto version = toolVersion (file, "--version");
    return version.startsWithChar ('v') && version.substring (1).getIntValue() >= 22;
}

bool ffmpegPresent (const File& file)
{
    return file != File {} && toolVersion (file, "-version").startsWith ("ffmpeg version ")
        && toolVersion (file.getSiblingFile ("ffprobe.exe"), "-version").startsWith ("ffprobe version ");
}

CopyResult installWithPermission()
{
    const auto direct = installBundles (standardVstFolder());
    if (direct != CopyResult::permission) return direct;

    const auto path = File::getSpecialLocation (File::currentExecutableFile).getFullPathName();
    SHELLEXECUTEINFOW request {};
    request.cbSize = sizeof (request);
    request.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    request.lpVerb = L"runas";
    request.lpFile = path.toWideCharPointer();
    request.lpParameters = machineArgument;
    request.nShow = SW_HIDE;
    if (! ShellExecuteExW (&request) || request.hProcess == nullptr) return CopyResult::permission;
    WaitForSingleObject (request.hProcess, INFINITE);
    DWORD code = static_cast<DWORD> (CopyResult::disk);
    GetExitCodeProcess (request.hProcess, &code);
    CloseHandle (request.hProcess);
    return code <= static_cast<DWORD> (CopyResult::rollback) ? static_cast<CopyResult> (code) : CopyResult::disk;
}

String copyMessage (CopyResult reason, Language language)
{
    switch (reason)
    {
        case CopyResult::permission: return translated (language, "Windows did not grant permission to install VST3 files.",
            "Windows n’a pas autorisé l’installation des VST3.", "Windows не разрешила установить файлы VST3.");
        case CopyResult::busy: return translated (language, "The VST3 files are in use. Close FL Studio and try again.",
            "Les VST3 sont utilisés. Ferme FL Studio puis réessaie.", "Файлы VST3 уже используются. Закройте FL Studio и попробуйте снова.");
        case CopyResult::payload: return translated (language, "The installer is incomplete. Download it again.",
            "L’installeur est incomplet. Télécharge-le à nouveau.", "Установщик загружен не полностью. Скачайте его снова.");
        case CopyResult::rollback: return translated (language, "A previous VST3 was saved in the temporary setup folder inside VST3.",
            "Un ancien VST3 a été gardé dans le dossier temporaire de l’installeur, dans VST3.", "Предыдущая версия плагина сохранена во временной папке установщика внутри VST3.");
        default: return translated (language, "Could not copy the VST3 files. Check the available disk space.",
            "Impossible de copier les VST3. Vérifie l’espace disque disponible.", "Не удалось скопировать файлы VST3. Проверьте свободное место на диске.");
    }
}
}

File standardVstFolder()
{
    wchar_t shared[MAX_PATH] {};
    if (FAILED (SHGetFolderPathW (nullptr, CSIDL_PROGRAM_FILES_COMMON, nullptr, SHGFP_TYPE_CURRENT, shared))) return {};
    return File (String (shared)).getChildFile ("VST3");
}

bool verifyPayload()
{
    const Payload payload;
    return validArchive (payload.archive, expectedEntries());
}

CopyResult installBundles (const File& destination)
{
    if (destination == File {} || isReparsePoint (destination)) return CopyResult::disk;
    InterProcessLock lock ("Shunsui Audio VST3 installation");
    if (! lock.enter (0)) return CopyResult::busy;

    Payload payload;
    const auto entries = expectedEntries();
    if (! validArchive (payload.archive, entries)) return CopyResult::payload;
    if (! destination.isDirectory() && ! CreateDirectoryW (destination.getFullPathName().toWideCharPointer(), nullptr))
    {
        const auto error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS || ! destination.isDirectory() || isReparsePoint (destination))
            return copyFailure (error);
    }

    WorkFolder staging (destination);
    const auto stageResult = staging.create();
    if (stageResult != ERROR_SUCCESS) return copyFailure (stageResult);

    const auto fresh = staging.folder.getChildFile ("incoming");
    const auto backup = staging.folder.getChildFile ("previous");
    if (! backup.createDirectory().wasOk()) return CopyResult::disk;
    for (const auto& entry : entries)
        if (! extract (payload.archive, entry, fresh.getChildFile (entry))) return CopyResult::disk;

    for (const auto& name : bundleNames)
    {
        const auto path = destination.getChildFile (name);
        if (path.exists() && (isReparsePoint (path) || ! path.isDirectory())) return CopyResult::disk;
        const auto binary = path.getChildFile ("Contents/x86_64-win").getChildFile (name);
        const auto access = binaryAccess (binary);
        if (access != ERROR_SUCCESS) return copyFailure (access);
    }

    std::array<bool, 2> backedUp {}, installed {};
    const auto rollback = [&] (DWORD error)
    {
        bool restored = true;
        for (std::size_t i = bundleNames.size(); i-- > 0;)
        {
            const auto& name = bundleNames[i];
            const auto target = destination.getChildFile (name);
            if (installed[i] && ! move (target, fresh.getChildFile (name))) restored = false;
            if (backedUp[i] && ! move (backup.getChildFile (name), target)) restored = false;
        }
        staging.preserve = ! restored;
        return restored ? copyFailure (error) : CopyResult::rollback;
    };

    for (std::size_t i = 0; i < bundleNames.size(); ++i)
    {
        const auto& name = bundleNames[i];
        const auto target = destination.getChildFile (name);
        if (target.exists())
        {
            if (! move (target, backup.getChildFile (name))) return rollback (GetLastError());
            backedUp[i] = true;
        }
        if (! move (fresh.getChildFile (name), target)) return rollback (GetLastError());
        installed[i] = true;
    }
    return CopyResult::success;
}

namespace
{
Result installAt (const File& data, const File& destination, Language language, const Progress& update)
{
    InterProcessLock lock ("Shunsui Audio setup");
    if (! lock.enter (0))
        return Result::fail (translated (language, "Another setup is already running.", "L’installeur est déjà ouvert.", "Установщик уже запущен."));
    if (! verifyPayload()) return Result::fail (copyMessage (CopyResult::payload, language));

    const auto tools = data.getChildFile ("Tools");
    if (! tools.createDirectory().wasOk())
        return Result::fail (translated (language, "Could not create the Shunsui Audio folder.", "Impossible de créer le dossier de Shunsui Audio.",
                                         "Не удалось создать папку Shunsui Audio."));
    WorkFolder working (data);
    if (working.create() != ERROR_SUCCESS)
        return Result::fail (translated (language, "Could not create a temporary folder.", "Impossible de créer un dossier temporaire.",
                                         "Не удалось создать временную папку."));

    update (0.05f, translated (language, "Checking audio tools…", "Vérification des outils audio…", "Проверка аудиоинструментов…"));
    const auto configFile = data.getChildFile ("tools.json");
    const auto config = JSON::parse (configFile);
    const auto portableNode = tools.getChildFile ("node-24.23.0/node.exe");
    const auto portableFfmpeg = tools.getChildFile ("ffmpeg-9.0.2/ffmpeg.exe");
    const auto ytDlp = tools.getChildFile ("yt-dlp.exe");
    auto node = configuredTool (config, "node");
    auto ffmpeg = configuredTool (config, "ffmpeg");
    const auto unpackError = [&]
    {
        return Result::fail (translated (language, "Could not unpack an audio tool.", "Impossible de décompresser un outil audio.",
                                         "Не удалось распаковать аудиоинструмент."));
    };

    if (! supportedNode (node))
    {
        node = portableNode;
        if (! supportedNode (node))
        {
            const auto archive = working.folder.getChildFile ("node.zip");
            if (const auto result = download (nodeDownload, archive, language, update, 0.08f, 0.26f); result.failed()) return result;
            ZipFile zip (archive);
            if (! extract (zip, "node-v24.23.0-win-x64/node.exe", node)
                || ! extract (zip, "node-v24.23.0-win-x64/LICENSE", node.getSiblingFile ("LICENSE.txt"))) return unpackError();
        }
    }
    if (! ffmpegPresent (ffmpeg))
    {
        ffmpeg = portableFfmpeg;
        if (! ffmpegPresent (ffmpeg))
        {
            const auto archive = working.folder.getChildFile ("ffmpeg.zip");
            if (const auto result = download (ffmpegDownload, archive, language, update, 0.26f, 0.67f); result.failed()) return result;
            ZipFile zip (archive);
            constexpr auto root = "ffmpeg-9.0.2-essentials_build/";
            if (! extract (zip, String (root) + "bin/ffmpeg.exe", ffmpeg)
                || ! extract (zip, String (root) + "bin/ffprobe.exe", ffmpeg.getSiblingFile ("ffprobe.exe"))
                || ! extract (zip, String (root) + "LICENSE", ffmpeg.getSiblingFile ("LICENSE.txt"))) return unpackError();
        }
    }
    if (! matches (ytDlp, ytDownload.sha256))
    {
        const auto incoming = working.folder.getChildFile ("yt-dlp.exe");
        if (const auto result = download (ytDownload, incoming, language, update, 0.67f, 0.82f); result.failed()) return result;
        if (! incoming.replaceFileIn (ytDlp)) return unpackError();
    }

    update (0.88f, translated (language, "Installing the VST3 plug-ins…", "Installation des VST3…", "Установка плагинов VST3…"));
    const auto copied = destination == standardVstFolder() ? installWithPermission() : installBundles (destination);
    if (copied != CopyResult::success)
        return Result::fail (copyMessage (copied, language));

    DynamicObject::Ptr settings = new DynamicObject();
    settings->setProperty ("node", node.getFullPathName());
    settings->setProperty ("ffmpeg", ffmpeg.getFullPathName());
    settings->setProperty ("ytDlp", ytDlp.getFullPathName());
    if (! configFile.replaceWithText (JSON::toString (var (settings.get()))))
        return Result::fail (translated (language, "Could not save the audio tool paths.", "Impossible d’enregistrer les chemins des outils audio.",
                                         "Не удалось сохранить пути к аудиоинструментам."));
    return Result::ok();
}
}

Result install (Language language, const Progress& update)
{
    const auto data = shunsui::appDirectory();
    return installAt (data, standardVstFolder(), language, update);
}
}
