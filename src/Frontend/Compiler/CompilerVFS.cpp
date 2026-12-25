#include "Frontend/Compiler/CompilerVFS.h"
#include "Frontend/Compiler/ToolchainLocator.h"
#include <miniz.h>
#include <bit>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>
#include "Hardware/Core/Logger.h"
#include "embedded_llvm_mos.h"

namespace fs = std::filesystem;

std::string CompilerVFS::tempDir;
std::string CompilerVFS::compilerPath;
bool CompilerVFS::initialized = false;

static void WriteFile(const std::string& path, std::span<const uint8_t> data) {
    fs::path tempPath(path);
    fs::create_directories(tempPath.parent_path());
    std::ofstream out(path, std::ios::binary);
    if (out && !data.empty()) {
        out.write(std::bit_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
}

void CompilerVFS::Initialize() {
    if (initialized) {
        return;
    }
    initialized = true;

    fs::path tempRoot = fs::temp_directory_path() / "65c02_sim_toolchain";
    fs::create_directories(tempRoot);
    tempDir = tempRoot.string();
    compilerPath = ToolchainLocator::FindCompiler();

    Core::Logger::Info("[CompilerVFS] Initializing at {} with compiler: {}", tempDir, compilerPath);

    std::vector<uint8_t> scratch;
    for (const auto& entry : GetEmbeddedLlvmMosFiles()) {
        if (entry.rawSize == 0) {
            WriteFile((tempRoot / entry.path).string(), {});
            continue;
        }
        scratch.resize(entry.rawSize);
        auto dstLen = static_cast<mz_ulong>(entry.rawSize);
        const int rc = mz_uncompress(
            scratch.data(), &dstLen, entry.data, static_cast<mz_ulong>(entry.compressedSize));
        if (rc != MZ_OK || dstLen != entry.rawSize) {
            Core::Logger::Error("[CompilerVFS] Failed to decompress {} (rc={})", entry.path, rc);
            continue;
        }
        WriteFile((tempRoot / entry.path).string(), {scratch.data(), entry.rawSize});
    }
}

void CompilerVFS::EnsureInitialized() {
    Initialize();
}

void CompilerVFS::Cleanup() {
    if (!tempDir.empty()) {
        std::error_code errorCode;
        fs::remove_all(tempDir, errorCode);
        tempDir.clear();
        compilerPath.clear();
    }
    initialized = false;
}

std::string CompilerVFS::GetTempDir() {
    EnsureInitialized();
    return tempDir;
}

std::string CompilerVFS::GetCompilerExecutable() {
    EnsureInitialized();
    return compilerPath;
}
