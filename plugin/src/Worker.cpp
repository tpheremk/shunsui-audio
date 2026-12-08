#include "Worker.h"
#include "AppPaths.h"

#if JUCE_WINDOWS
 #define NOMINMAX
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
#elif JUCE_MAC
 #include <cerrno>
 #include <csignal>
 #include <dlfcn.h>
 #include <fcntl.h>
 #include <spawn.h>
 #include <sys/wait.h>
 #include <crt_externs.h>
 #include <unistd.h>
#endif
#include <cstddef>

using namespace juce;
using shunsui::appDirectory;

namespace
{
File backendScript()
{
#if JUCE_WINDOWS
    HMODULE module = nullptr;
    if (! GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCWSTR> (&backendScript), &module))
        return {};
    wchar_t path[32768] {};
    const auto length = GetModuleFileNameW (module, path, static_cast<DWORD> (std::size (path)));
    if (length == 0 || length == std::size (path))
        return {};

    const File moduleFile { String (path) };
#else
    Dl_info module {};
    if (dladdr (reinterpret_cast<const void*> (&backendScript), &module) == 0 || module.dli_fname == nullptr)
        return {};
    const File moduleFile (String::fromUTF8 (module.dli_fname));
#endif
    return moduleFile.getParentDirectory().getParentDirectory().getChildFile ("Resources/download.mjs");
}

#if JUCE_WINDOWS
std::wstring quoted (const String& value)
{
    std::wstring result = L"\"";
    size_t backslashes = 0;
    for (const wchar_t character : std::wstring (value.toWideCharPointer()))
    {
        if (character == L'\\')
        {
            ++backslashes;
            continue;
        }
        result.append (character == L'"' ? 2 * backslashes + 1 : backslashes, L'\\');
        result += character;
        backslashes = 0;
    }
    result.append (2 * backslashes, L'\\');
    return result + L'"';
}
#endif

var readProgress (const File& journal, int64& lastSize)
{
    auto stream = journal.createInputStream();
    if (stream == nullptr)
        return {};

    const auto size = stream->getTotalLength();
    if (size == lastSize || ! stream->setPosition (jmax (int64 (0), size - 16384)))
        return {};
    lastSize = size;
    MemoryBlock buffer;
    stream->readIntoMemoryBlock (buffer, 16384);
    const std::string_view tail (static_cast<const char*> (buffer.getData()), buffer.getSize());
    const auto end = tail.rfind ('\n');
    if (end == std::string_view::npos || end == 0)
        return {};
    const auto preceding = tail.rfind ('\n', end - 1);
    const auto start = preceding == std::string_view::npos ? std::size_t (0) : preceding + 1;
    return JSON::parse (String::fromUTF8 (tail.data() + start, static_cast<int> (end - start)));
}

#if JUCE_WINDOWS
// Let Node report startup errors without inheriting any unrelated host handles.
struct ProcessOutput
{
    STARTUPINFOEXW startup {};
    std::vector<std::byte> attributes;
    HANDLE input = INVALID_HANDLE_VALUE, log = INVALID_HANDLE_VALUE;

    bool open (const File& file)
    {
        SECURITY_ATTRIBUTES inheritable { sizeof (SECURITY_ATTRIBUTES), nullptr, TRUE };
        input = CreateFileW (L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, nullptr);
        log = CreateFileW (file.getFullPathName().toWideCharPointer(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           &inheritable, CREATE_NEW, 0, nullptr);
        if (input == INVALID_HANDLE_VALUE || log == INVALID_HANDLE_VALUE)
            return false;

        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList (nullptr, 1, 0, &bytes);
        if (bytes == 0)
            return false;
        attributes.resize (bytes);
        auto* list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST> (attributes.data());
        if (! InitializeProcThreadAttributeList (list, 1, 0, &bytes))
            return false;
        startup.lpAttributeList = list;
        handles[0] = input;
        handles[1] = log;
        if (! UpdateProcThreadAttribute (list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof (handles), nullptr, nullptr))
            return false;

        startup.StartupInfo.cb = sizeof (startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = input;
        startup.StartupInfo.hStdOutput = log;
        startup.StartupInfo.hStdError = log;
        return true;
    }

    ~ProcessOutput()
    {
        if (startup.lpAttributeList != nullptr) DeleteProcThreadAttributeList (startup.lpAttributeList);
        if (input != INVALID_HANDLE_VALUE) CloseHandle (input);
        if (log != INVALID_HANDLE_VALUE) CloseHandle (log);
    }

private:
    HANDLE handles[2] {};
};
#endif
}

File Worker::exportDirectory()
{
    return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Shunsui Audio/WAV");
}

Worker::~Worker()
{
    releaseProcess();
}

void Worker::start (const String& mode, const String& input)
{
    if (busy() || input.trim().isEmpty())
        return;

    current = {};
    progressBytes = 0;
    const auto fail = [this] (const String& messageId)
    {
        releaseProcess();
        current.phase = "error";
        current.messageId = messageId;
    };

    const auto dependencies = JSON::parse (appDirectory().getChildFile ("tools.json"));
    const auto node = dependencies.getProperty ("node", {}).toString();
    const auto ytDlp = dependencies.getProperty ("ytDlp", {}).toString();
    const auto ffmpeg = dependencies.getProperty ("ffmpeg", {}).toString();
    if (! File::isAbsolutePath (node) || ! File (node).existsAsFile())
    {
        fail ("nodeMissing");
        return;
    }

    const auto script = backendScript();
    if (! script.existsAsFile())
    {
        fail ("engineMissing");
        return;
    }

    workDirectory = appDirectory().getChildFile ("Jobs").getChildFile (Uuid().toString());
    if (workDirectory.createDirectory().failed())
    {
        fail ("workFolderError");
        return;
    }

    const StringArray arguments { node, script.getFullPathName(), mode, input.trim(),
                                  workDirectory.getFullPathName(), exportDirectory().getFullPathName(), ytDlp, ffmpeg,
                                  appDirectory().getChildFile ("Cache").getFullPathName() };
    const auto error = startProcess (arguments);
    if (error.isNotEmpty())
    {
        fail (error);
        return;
    }
    current.phase = "resolving";
    current.messageId = "starting";
}

#if JUCE_WINDOWS
bool Worker::busy() const { return process != nullptr; }

String Worker::startProcess (const StringArray& arguments)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    job = CreateJobObjectW (nullptr, nullptr);
    if (job == nullptr || ! SetInformationJobObject (job, JobObjectExtendedLimitInformation, &limits, sizeof (limits)))
        return "engineStartError";

    std::wstring command;
    for (const auto& argument : arguments)
    {
        if (! command.empty())
            command += L' ';
        command += quoted (argument);
    }

    ProcessOutput output;
    if (! output.open (workDirectory.getChildFile ("engine.log")))
        return "engineLogError";

    PROCESS_INFORMATION child {};
    if (! CreateProcessW (arguments[0].toWideCharPointer(), command.data(), nullptr, nullptr, TRUE,
                          CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                          workDirectory.getFullPathName().toWideCharPointer(), &output.startup.StartupInfo, &child))
        return "engineStartError";

    process = child.hProcess;
    const bool started = AssignProcessToJobObject (job, process) && ResumeThread (child.hThread) != DWORD (-1);
    CloseHandle (child.hThread);
    if (! started)
    {
        TerminateProcess (process, 1);
        return "engineStartError";
    }
    return {};
}

bool Worker::processFinished (int& exitCode) const
{
    if (WaitForSingleObject (process, 0) != WAIT_OBJECT_0)
        return false;
    DWORD code = 0;
    GetExitCodeProcess (process, &code);
    exitCode = static_cast<int> (code);
    return true;
}
#else
bool Worker::busy() const { return process > 0; }

String Worker::startProcess (const StringArray& arguments)
{
    // Keep the worker and any downloader/converter children in their own process group.
    posix_spawnattr_t attributes;
    if (posix_spawnattr_init (&attributes) != 0)
        return "engineStartError";
    const ScopeGuard destroyAttributes { [&] { posix_spawnattr_destroy (&attributes); } };
    if (posix_spawnattr_setflags (&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT | POSIX_SPAWN_SETPGROUP) != 0
        || posix_spawnattr_setpgroup (&attributes, 0) != 0)
        return "engineStartError";

    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init (&actions) != 0)
        return "engineStartError";
    const ScopeGuard destroyActions { [&] { posix_spawn_file_actions_destroy (&actions); } };
    const auto log = workDirectory.getChildFile ("engine.log").getFullPathName();
    if (posix_spawn_file_actions_addopen (&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) != 0
        || posix_spawn_file_actions_addopen (&actions, STDOUT_FILENO, log.toRawUTF8(), O_WRONLY | O_CREAT | O_EXCL, 0600) != 0
        || posix_spawn_file_actions_adddup2 (&actions, STDOUT_FILENO, STDERR_FILENO) != 0)
        return "engineLogError";

    std::vector<std::string> storage;
    storage.reserve (static_cast<std::size_t> (arguments.size()));
    for (const auto& argument : arguments)
        storage.emplace_back (argument.toRawUTF8());
    std::vector<char*> argv;
    argv.reserve (storage.size() + 1);
    for (auto& argument : storage)
        argv.push_back (argument.data());
    argv.push_back (nullptr);

    pid_t child = -1;
    if (posix_spawn (&child, argv.front(), &actions, &attributes, argv.data(), *_NSGetEnviron()) != 0)
        return "engineStartError";
    process = child;
    return {};
}

bool Worker::processFinished (int& exitCode) const
{
    // Keep the child PID reserved until releaseProcess can safely clean up its group.
    siginfo_t status {};
    if (waitid (P_PID, static_cast<id_t> (process), &status, WEXITED | WNOHANG | WNOWAIT) != 0)
        return errno == ECHILD;
    if (status.si_pid == 0)
        return false;
    exitCode = status.si_code == CLD_EXITED ? status.si_status : 128 + status.si_status;
    return true;
}
#endif

void Worker::poll()
{
    if (! busy())
        return;

    int exitCode = 0;
    const auto finished = processFinished (exitCode);
    auto next = readProgress (workDirectory.getChildFile ("progress.jsonl"), progressBytes);
    String engineLog;
    if (finished)
    {
        auto terminal = JSON::parse (workDirectory.getChildFile ("status.json"));
        if (! terminal.isObject())
        {
            engineLog = workDirectory.getChildFile ("engine.log").loadFileAsString();
            constexpr auto marker = "SHUNSUI_RESULT ";
            terminal = JSON::parse (engineLog.fromLastOccurrenceOf (marker, false, false).upToFirstOccurrenceOf ("\n", false, false));
        }
        if (terminal.isObject()) next = std::move (terminal);
    }
    if (next.isObject())
    {
        const auto read = [&next] (const char* key) { return next.getProperty (key, {}).toString(); };
        current.phase = read ("phase");
        current.messageId = read ("messageId");
        current.detail = read ("detail");
        current.platform = read ("platform");
        current.title = read ("title");
        current.artist = read ("artist");
        current.key = read ("key");
        current.progress = static_cast<int> (next.getProperty ("progress", -1));
        current.bpm = static_cast<int> (next.getProperty ("bpm", 0));
        const auto path = read ("wav");
        current.wav = File::isAbsolutePath (path) ? File (path) : File {};
    }

    if (finished)
    {
        if (current.phase != "ready" && current.phase != "analyzed" && current.phase != "error")
        {
            const auto code = "0x" + String::toHexString (static_cast<uint32> (exitCode)).toUpperCase();
            String reason;
            for (const auto* error : { "ERR_MODULE_NOT_FOUND", "ERR_ACCESS_DENIED", "SyntaxError", "EPERM", "EACCES", "ENOSPC" })
                if (engineLog.contains (error)) { reason = error; break; }
            const auto details = reason.isEmpty() ? code : code + ", " + reason;
            current.phase = "error";
            current.messageId = "engineStopped";
            current.detail = details;
            appDirectory().getChildFile ("last-engine-error.txt").replaceWithText (Time::getCurrentTime().toISO8601 (true) + " " + details + "\n");
        }
        releaseProcess();
    }
}

void Worker::releaseProcess()
{
#if JUCE_WINDOWS
    if (job != nullptr)
    {
        CloseHandle (job);
        job = nullptr;
    }
    if (process != nullptr)
    {
        WaitForSingleObject (process, 400);
        CloseHandle (process);
        process = nullptr;
    }
#else
    if (busy())
    {
        siginfo_t status {};
        int observed;
        do { observed = waitid (P_PID, static_cast<id_t> (process), &status, WEXITED | WNOHANG | WNOWAIT); }
        while (observed != 0 && errno == EINTR);
        if (observed == 0)
        {
            kill (-process, SIGKILL);
            while (waitpid (process, nullptr, 0) == -1 && errno == EINTR) {}
        }
        process = -1;
    }
#endif
    if (workDirectory != File {})
    {
        workDirectory.deleteRecursively();
        workDirectory = File {};
    }
}

void Worker::cancel()
{
    poll();
    if (busy())
    {
        releaseProcess();
        current.phase = "cancelled";
        current.messageId = "cancelled";
    }
}
