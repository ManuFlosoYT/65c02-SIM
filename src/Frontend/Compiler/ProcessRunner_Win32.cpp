#include "ProcessRunner.h"
#include <fstream>
#include <string>
#include <string_view>
#include <windows.h>

static void WriteTextFile(const std::string& path, const std::string& txt) {
    std::ofstream out(path, std::ios::binary);
    if (out) {
        out << txt;
    }
}

static std::wstring ToWide(std::string_view utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return std::wstring(utf8.begin(), utf8.end());
    }
    std::wstring wide(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
    return wide;
}

int ProcessRunner::PlatformRunCommand(const std::string& cmd,
                                      const std::string& logFile,
                                      const std::filesystem::path& workingDir) {
    SECURITY_ATTRIBUTES saAttr;
    saAttr.nLength = sizeof(SECURITY_ATTRIBUTES);
    saAttr.bInheritHandle = TRUE;
    saAttr.lpSecurityDescriptor = nullptr;

    const std::wstring logFileW = ToWide(logFile);
    HANDLE hLog = CreateFileW(logFileW.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &saAttr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hLog == INVALID_HANDLE_VALUE) {
        return -1;
    }

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.hStdError = hLog;
    si.hStdOutput = hLog;
    si.dwFlags |= STARTF_USESTDHANDLES;
    ZeroMemory(&pi, sizeof(pi));

    std::wstring mutableCmdW = ToWide(cmd);
    const std::wstring workingDirW = workingDir.wstring();
    const wchar_t* lpCurrentDir = workingDir.empty() ? nullptr : workingDirW.c_str();
    if (!CreateProcessW(nullptr, mutableCmdW.data(), nullptr, nullptr, TRUE, 0, nullptr, lpCurrentDir, &si, &pi)) {
        CloseHandle(hLog);
        WriteTextFile(logFile, "Error: Failed to execute process: error code " + std::to_string(GetLastError()) + "\n");
        return -1;
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hLog);

    return static_cast<int>(exitCode);
}
