#include "Frontend/Platform/PlatformUtils.h"
#include "ffmpeg_win_manifest.h"

#include <SDL3/SDL.h>
#include <windows.h>
#include <csetjmp>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>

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
    const wchar_t* pathEnv = _wgetenv(L"PATH");
    if (pathEnv == nullptr || pathEnv[0] == L'\0') {
        return {};
    }
    const std::filesystem::path namePath(name);
    const bool hasExt = namePath.has_extension();
    const wchar_t* pathExtEnv = _wgetenv(L"PATHEXT");
    const std::wstring_view pathExtView =
        (pathExtEnv != nullptr && pathExtEnv[0] != L'\0') ? pathExtEnv : L".COM;.EXE;.BAT;.CMD";

    std::error_code ec;
    const std::wstring_view pathView(pathEnv);
    size_t start = 0;
    while (start <= pathView.size()) {
        const size_t sep = pathView.find(L';', start);
        std::wstring_view dir = (sep == std::wstring_view::npos)
                                    ? pathView.substr(start)
                                    : pathView.substr(start, sep - start);
        if (dir.size() >= 2 && dir.front() == L'"' && dir.back() == L'"') {
            dir.remove_prefix(1);
            dir.remove_suffix(1);
        }
        if (!dir.empty()) {
            const std::filesystem::path base = std::filesystem::path(dir) / namePath;
            if (std::filesystem::is_regular_file(base, ec) && !ec) {
                return base;
            }
            if (!hasExt) {
                size_t extStart = 0;
                while (extStart <= pathExtView.size()) {
                    const size_t extSep = pathExtView.find(L';', extStart);
                    const std::wstring_view ext = (extSep == std::wstring_view::npos)
                                                      ? pathExtView.substr(extStart)
                                                      : pathExtView.substr(extStart, extSep - extStart);
                    if (!ext.empty()) {
                        std::filesystem::path candidate = base;
                        candidate += ext;
                        ec.clear();
                        if (std::filesystem::is_regular_file(candidate, ec) && !ec) {
                            return candidate;
                        }
                    }
                    if (extSep == std::wstring_view::npos) {
                        break;
                    }
                    extStart = extSep + 1;
                }
            }
        }
        if (sep == std::wstring_view::npos) {
            break;
        }
        start = sep + 1;
    }
    return {};
}

std::filesystem::path GetExecutablePath() {
    static const std::filesystem::path cached = []() -> std::filesystem::path {
        std::wstring buffer(MAX_PATH, L'\0');
        while (true) {
            const DWORD len = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
            if (len == 0) {
                return {};
            }
            if (len < buffer.size()) {
                buffer.resize(len);
                return std::filesystem::path(buffer);
            }
            buffer.resize(buffer.size() * 2);
        }
    }();
    return cached;
}

bool CanSelfUpdate() noexcept {
    try {
        const auto exePath = GetExecutablePath();
        if (exePath.empty()) {
            return false;
        }
        const auto probePath =
            exePath.parent_path() /
            (L".sim_65c02_write_probe_" + std::to_wstring(GetCurrentProcessId()) + L"_" +
             std::to_wstring(GetTickCount64()));
        HANDLE hFile = CreateFileW(probePath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                   FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (hFile == INVALID_HANDLE_VALUE) {
            return false;
        }
        CloseHandle(hFile);
        return true;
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

    const auto exePath = GetExecutablePath();
    const std::wstring exeW = exePath.wstring();
    const std::wstring oldW = exeW + L".old";
    const std::wstring newW = downloadedBinaryPath.wstring();

    if (!MoveFileExW(exeW.c_str(), oldW.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        outError = std::format("Failed to back up current executable (Win32 error {}).", GetLastError());
        return false;
    }
    if (!MoveFileExW(newW.c_str(), exeW.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
        const DWORD err = GetLastError();
        MoveFileExW(oldW.c_str(), exeW.c_str(), MOVEFILE_REPLACE_EXISTING);
        outError = std::format("Failed to replace executable (Win32 error {}).", err);
        return false;
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exeW.c_str(), nullptr, nullptr, nullptr, FALSE, DETACHED_PROCESS, nullptr, nullptr, &si, &pi)) {
        outError = std::format("Failed to restart updated executable (Win32 error {}).", GetLastError());
        return false;
    }
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return true;
}

std::filesystem::path GetAppConfigDirectory() {
    static const std::filesystem::path cached = GetExecutableDirectory();
    return cached;
}

std::filesystem::path GetAppDataDirectory() {
    static const std::filesystem::path cached = GetExecutableDirectory();
    return cached;
}

std::filesystem::path GetTempFilePath(std::string_view filename) {
    std::error_code ec;
    auto tempDir = std::filesystem::temp_directory_path(ec);
    if (ec || tempDir.empty()) {
        tempDir = GetExecutableDirectory();
    }
    return tempDir / filename;
}

char GetEnvPathDelimiter() {
    return ';';
}

std::string AppendExecutableExtension(std::string_view binaryName) {
    if (!binaryName.ends_with(".exe")) {
        return std::string(binaryName) + ".exe";
    }
    return std::string(binaryName);
}

std::string CaptureStackTrace() {
    std::array<void*, 62> stack{};
    WORD frames = CaptureStackBackTrace(0, 62, stack.data(), nullptr);
    std::string result;
    for (WORD i = 0; i < frames; ++i) {
        result += std::format("[{}] 0x{:016X}\n", i, reinterpret_cast<uintptr_t>(stack[i]));
    }
    return result.empty() ? "No stack trace available." : result;
}

struct WinCrashContext {
    jmp_buf jumpBuf;
    WinCrashContext* prev = nullptr;
    std::string* outErrorMessage = nullptr;
};

static thread_local WinCrashContext* t_winCrashContext = nullptr;

static LONG WINAPI VectoredCrashHandler(PEXCEPTION_POINTERS pExceptionInfo) {
    if (!pExceptionInfo || !pExceptionInfo->ExceptionRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    DWORD code = pExceptionInfo->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_ACCESS_VIOLATION ||
        code == EXCEPTION_ILLEGAL_INSTRUCTION ||
        code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        code == EXCEPTION_STACK_OVERFLOW ||
        code == EXCEPTION_PRIV_INSTRUCTION) {
        std::string codeStr;
        if (code == EXCEPTION_ACCESS_VIOLATION) codeStr = "Access Violation (0xC0000005)";
        else if (code == EXCEPTION_ILLEGAL_INSTRUCTION) codeStr = "Illegal Instruction (0xC000001D)";
        else if (code == EXCEPTION_INT_DIVIDE_BY_ZERO) codeStr = "Integer Divide by Zero (0xC0000094)";
        else if (code == EXCEPTION_STACK_OVERFLOW) codeStr = "Stack Overflow (0xC00000FD)";
        else codeStr = std::format("Hardware Exception (0x{:08X})", code);

        std::string trace = CaptureStackTrace();
        std::string errorMsg = std::format("Fatal OS error: {}\n\nStack trace:\n{}", codeStr, trace);

        if (t_winCrashContext && t_winCrashContext->outErrorMessage) {
            *t_winCrashContext->outErrorMessage = std::move(errorMsg);
            longjmp(t_winCrashContext->jumpBuf, 1);
        }

        ExitThread(1);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void InstallCrashHandler() {
    static bool s_installed = false;
    if (!s_installed) {
        AddVectoredExceptionHandler(1, VectoredCrashHandler);
        s_installed = true;
    }
}

bool RunProtected(const std::function<void()>& fn, std::string& outErrorMessage) {
    InstallCrashHandler();

    WinCrashContext ctx;
    ctx.prev = t_winCrashContext;
    ctx.outErrorMessage = &outErrorMessage;
    t_winCrashContext = &ctx;

    if (setjmp(ctx.jumpBuf) != 0) {
        t_winCrashContext = ctx.prev;
        return false;
    }

    try {
        fn();
    } catch (const std::exception& e) {
        outErrorMessage = std::format("Unhandled C++ exception: {}\n\nStack trace:\n{}", e.what(), CaptureStackTrace());
        t_winCrashContext = ctx.prev;
        return false;
    } catch (...) {
        outErrorMessage = std::format("Unhandled unknown C++ exception\n\nStack trace:\n{}", CaptureStackTrace());
        t_winCrashContext = ctx.prev;
        return false;
    }

    t_winCrashContext = ctx.prev;
    return true;
}

void EnsurePlatformDependencies() {
    if (const auto exePath = GetExecutablePath(); !exePath.empty()) {
        const std::wstring oldPath = exePath.wstring() + L".old";
        DeleteFileW(oldPath.c_str());
    }
}

void EnsureVideoEncoderDependencies() {
    const wchar_t* localAppData = _wgetenv(L"LOCALAPPDATA");
    std::filesystem::path baseDir;
    if (localAppData && *localAppData) {
        baseDir = localAppData;
    } else {
        const wchar_t* tempDir = _wgetenv(L"TEMP");
        if (tempDir && *tempDir) {
            baseDir = tempDir;
        } else {
            std::error_code ec;
            baseDir = std::filesystem::temp_directory_path(ec);
        }
    }

    std::filesystem::path binDir = baseDir / Frontend::kAppDirName / "bin";
    std::error_code ec;
    std::filesystem::create_directories(binDir, ec);

    for (const auto& [resName, fileName] : Frontend::Platform::Detail::kEmbeddedFFmpegDlls) {
        HRSRC hRes = FindResourceW(nullptr, resName, MAKEINTRESOURCEW(10));
        if (!hRes) {
            continue;
        }
        const DWORD size = SizeofResource(nullptr, hRes);
        if (size == 0) {
            continue;
        }

        std::filesystem::path destPath = binDir / fileName;
        std::error_code existsEc;
        if (std::filesystem::exists(destPath, existsEc) && !existsEc) {
            std::error_code sizeEc;
            if (std::filesystem::file_size(destPath, sizeEc) == size && !sizeEc) {
                continue;
            }
        }

        HGLOBAL hData = LoadResource(nullptr, hRes);
        if (!hData) {
            continue;
        }
        const void* data = LockResource(hData);
        if (!data) {
            continue;
        }

        std::ofstream out(destPath, std::ios::binary | std::ios::trunc);
        if (out.is_open()) {
            out.write(reinterpret_cast<const char*>(data), size);
        }
    }

    SetDllDirectoryW(binDir.c_str());
}

void ShowSoftKeyboard() {}
bool IsTouchDevice() { return false; }

}  // namespace Frontend::Platform
