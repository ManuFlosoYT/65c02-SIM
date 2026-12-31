#include "Frontend/Platform/PlatformUtils.h"

#include <SDL3/SDL.h>
#include <csetjmp>
#include <csignal>
#include <execinfo.h>
#include <pthread.h>
#include <unistd.h>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <string>
#include <system_error>

#include "Frontend/FrontendConstants.h"

namespace Frontend::Platform {

bool OpenURL(std::string_view url) {
    if (url.empty()) {
        return false;
    }
    std::string nullTerminatedUrl(url);
    return SDL_OpenURL(nullTerminatedUrl.c_str());
}

std::filesystem::path GetExecutableDirectory() {
    const auto exePath = GetExecutablePath();
    return exePath.empty() ? std::filesystem::current_path() : exePath.parent_path();
}

std::filesystem::path FindExecutableInPath(std::string_view name) {
    if (name.empty()) {
        return {};
    }
    const char* pathEnv = std::getenv("PATH");
    if (pathEnv == nullptr || pathEnv[0] == '\0') {
        return {};
    }
    const std::string_view pathView(pathEnv);
    std::error_code ec;
    size_t start = 0;
    while (start <= pathView.size()) {
        const size_t sep = pathView.find(':', start);
        const std::string_view dir = (sep == std::string_view::npos)
                                         ? pathView.substr(start)
                                         : pathView.substr(start, sep - start);
        const std::filesystem::path candidate =
            dir.empty() ? std::filesystem::path(name) : std::filesystem::path(dir) / name;
        if (access(candidate.c_str(), X_OK) == 0 && !std::filesystem::is_directory(candidate, ec)) {
            return candidate;
        }
        if (sep == std::string_view::npos) {
            break;
        }
        start = sep + 1;
    }
    return {};
}

static bool IsDirectoryWritable(const std::filesystem::path& dir) {
    return !dir.empty() && access(dir.c_str(), W_OK) == 0;
}

std::filesystem::path GetExecutablePath() {
    static const std::filesystem::path cached = []() -> std::filesystem::path {
        std::error_code ec;
        auto exePath = std::filesystem::read_symlink("/proc/self/exe", ec);
        if (!ec && !exePath.empty()) {
            return exePath;
        }
        return {};
    }();
    return cached;
}

bool CanSelfUpdate() noexcept {
    if (std::getenv("FLATPAK_ID") != nullptr) {
        return false;
    }
    try {
        const auto exePath = GetExecutablePath();
        return !exePath.empty() && IsDirectoryWritable(exePath.parent_path());
    } catch (...) {
        return false;
    }
}

bool ReplaceExecutableAndRestart(const std::filesystem::path& downloadedBinaryPath, std::string& outError) {
    if (!CanSelfUpdate()) {
        outError = "Self-update is not permitted for this installation.";
        return false;
    }

    std::error_code ec;
    if (!std::filesystem::exists(downloadedBinaryPath, ec) || ec) {
        outError = "Downloaded update binary does not exist.";
        return false;
    }

    constexpr auto kExecPerms = std::filesystem::perms::owner_exec |
                                std::filesystem::perms::group_exec |
                                std::filesystem::perms::others_exec;
    std::filesystem::permissions(downloadedBinaryPath, kExecPerms, std::filesystem::perm_options::add, ec);
    if (ec) {
        outError = std::format("Failed to mark downloaded binary as executable: {}", ec.message());
        return false;
    }

    const auto exePath = GetExecutablePath();
    std::filesystem::rename(downloadedBinaryPath, exePath, ec);
    if (ec) {
        // Fallback across filesystems (e.g. EXDEV): stage next to target before atomic rename.
        const auto stagedPath = exePath.parent_path() / (exePath.filename().string() + ".new");
        std::error_code stageEc;
        std::filesystem::copy_file(downloadedBinaryPath, stagedPath,
                                   std::filesystem::copy_options::overwrite_existing, stageEc);
        if (stageEc) {
            outError = std::format("Failed to stage update binary: {}", stageEc.message());
            return false;
        }

        std::filesystem::permissions(stagedPath, kExecPerms, std::filesystem::perm_options::add, stageEc);
        if (stageEc) {
            std::error_code rmEc;
            std::filesystem::remove(stagedPath, rmEc);
            outError = std::format("Failed to mark staged binary as executable: {}", stageEc.message());
            return false;
        }

        std::filesystem::rename(stagedPath, exePath, stageEc);
        if (stageEc) {
            std::error_code rmEc;
            std::filesystem::remove(stagedPath, rmEc);
            outError = std::format("Failed to replace executable: {}", stageEc.message());
            return false;
        }

        std::error_code rmEc;
        std::filesystem::remove(downloadedBinaryPath, rmEc);
    }

    std::string exeStr = exePath.string();
    const pid_t pid = fork();
    if (pid < 0) {
        outError = std::format("Failed to spawn updated executable: {}", std::strerror(errno));
        return false;
    }
    if (pid == 0) {
        setsid();
        std::array<char*, 2> argv = {exeStr.data(), nullptr};
        execv(exeStr.c_str(), argv.data());
        _exit(127);
    }
    return true;
}

static std::filesystem::path ResolveXdgAppDirectory(const char* xdgEnvVar, const std::filesystem::path& homeSubdir) {
    const auto exeDir = GetExecutableDirectory();
    if (IsDirectoryWritable(exeDir)) {
        return exeDir;
    }

    std::error_code ec;
    std::filesystem::path base;
    if (const char* env = std::getenv(xdgEnvVar); env != nullptr && *env != '\0') {
        base = env;
    } else if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        base = std::filesystem::path(home) / homeSubdir;
    } else {
        base = std::filesystem::temp_directory_path(ec);
    }

    auto dir = base / Frontend::kAppDirName;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::filesystem::path GetAppConfigDirectory() {
    static const std::filesystem::path cached = ResolveXdgAppDirectory("XDG_CONFIG_HOME", ".config");
    return cached;
}

std::filesystem::path GetAppDataDirectory() {
    static const std::filesystem::path cached =
        ResolveXdgAppDirectory("XDG_DATA_HOME", std::filesystem::path(".local") / "share");
    return cached;
}

std::filesystem::path GetTempFilePath(std::string_view filename) {
    std::error_code ec;
    auto tempDir = std::filesystem::temp_directory_path(ec);
    if (ec || tempDir.empty()) {
        tempDir = "/tmp";
    }
    return tempDir / filename;
}

char GetEnvPathDelimiter() {
    return ':';
}

std::string AppendExecutableExtension(std::string_view binaryName) {
    return std::string(binaryName);
}

std::string CaptureStackTrace() {
    std::array<void*, 64> callstack{};
    int frames = backtrace(callstack.data(), static_cast<int>(callstack.size()));
    char** strs = backtrace_symbols(callstack.data(), frames);
    if (!strs) {
        return "No stack trace available.";
    }
    std::string result;
    for (int i = 0; i < frames; ++i) {
        result += strs[i];
        result += '\n';
    }
    free(strs);
    return result;
}

struct PosixCrashContext {
    sigjmp_buf jumpBuf;
    PosixCrashContext* prev = nullptr;
    std::string* outErrorMessage = nullptr;
};

static thread_local PosixCrashContext* t_posixCrashContext = nullptr;

static void CrashSignalHandler(int sig, siginfo_t* info, void* /*ucontext*/) {
    std::string sigName;
    switch (sig) {
        case SIGSEGV: sigName = "Segmentation fault (SIGSEGV)"; break;
        case SIGBUS:  sigName = "Bus error (SIGBUS)"; break;
        case SIGFPE:  sigName = "Floating point exception (SIGFPE)"; break;
        case SIGILL:  sigName = "Illegal instruction (SIGILL)"; break;
        case SIGABRT: sigName = "Process abort (SIGABRT)"; break;
        default:      sigName = std::format("Signal {}", sig); break;
    }

    std::string faultAddr;
    if (info && (sig == SIGSEGV || sig == SIGBUS)) {
        faultAddr = std::format(" at address 0x{:X}", reinterpret_cast<uintptr_t>(info->si_addr));
    }

    std::string trace = CaptureStackTrace();
    std::string errorMsg = std::format("Fatal OS error: {}{}\n\nStack trace:\n{}", sigName, faultAddr, trace);

    if (t_posixCrashContext && t_posixCrashContext->outErrorMessage) {
        *t_posixCrashContext->outErrorMessage = std::move(errorMsg);
        siglongjmp(t_posixCrashContext->jumpBuf, 1);
    }

    pthread_exit(nullptr);
}

void InstallCrashHandler() {
    static bool s_installed = false;
    if (s_installed) {
        return;
    }
    s_installed = true;

    struct sigaction sa{};
    sa.sa_sigaction = CrashSignalHandler;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);

    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    sigaction(SIGFPE, &sa, nullptr);
    sigaction(SIGILL, &sa, nullptr);
    sigaction(SIGABRT, &sa, nullptr);
}

static void SetupAlternateStack() {
    static thread_local std::array<char, 64 * 1024> t_altStack;
    static thread_local bool t_altStackInstalled = false;
    if (!t_altStackInstalled) {
        stack_t ss{};
        ss.ss_sp = t_altStack.data();
        ss.ss_size = t_altStack.size();
        ss.ss_flags = 0;
        sigaltstack(&ss, nullptr);
        t_altStackInstalled = true;
    }
}

bool RunProtected(const std::function<void()>& fn, std::string& outErrorMessage) {
    InstallCrashHandler();
    SetupAlternateStack();

    PosixCrashContext ctx;
    ctx.prev = t_posixCrashContext;
    ctx.outErrorMessage = &outErrorMessage;
    t_posixCrashContext = &ctx;

    if (sigsetjmp(ctx.jumpBuf, 0) != 0) {
        t_posixCrashContext = ctx.prev;
        return false;
    }

    try {
        fn();
    } catch (const std::exception& e) {
        outErrorMessage = std::format("Unhandled C++ exception: {}\n\nStack trace:\n{}", e.what(), CaptureStackTrace());
        t_posixCrashContext = ctx.prev;
        return false;
    } catch (...) {
        outErrorMessage = std::format("Unhandled unknown C++ exception\n\nStack trace:\n{}", CaptureStackTrace());
        t_posixCrashContext = ctx.prev;
        return false;
    }

    t_posixCrashContext = ctx.prev;
    return true;
}

void EnsurePlatformDependencies() {
    if (!IsDirectoryWritable(GetExecutableDirectory())) {
        GetAppConfigDirectory();
        const auto dataDir = GetAppDataDirectory();
        std::error_code ec;
        std::filesystem::current_path(dataDir, ec);
    }
}

void EnsureVideoEncoderDependencies() {}

void ShowSoftKeyboard() {}
bool IsTouchDevice() { return false; }

}  // namespace Frontend::Platform
