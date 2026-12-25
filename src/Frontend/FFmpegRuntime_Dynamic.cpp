#include "Frontend/FFmpegRuntime.h"

#include <array>
#include <bit>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <miniz.h>
#include <mutex>
#include <system_error>
#include <type_traits>
#include <vector>

#include "Frontend/FFmpegEmbeddedTypes.h"
#include "Hardware/Core/Logger.h"

namespace Frontend::FFmpegRuntime {

namespace {

Api s_api{};
bool s_loaded = false;
std::once_flag s_loadOnce;

std::filesystem::path GetCacheDirectory() {
    if (const char* xdgCache = std::getenv("XDG_CACHE_HOME"); xdgCache != nullptr && *xdgCache != '\0') {
        return std::filesystem::path(xdgCache) / "65c02-SIM" / "ffmpeg";
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home) / ".cache" / "65c02-SIM" / "ffmpeg";
    }
    std::error_code ec;
    return std::filesystem::temp_directory_path(ec) / "65c02-SIM" / "ffmpeg";
}

bool EnsureExtracted(const std::filesystem::path& destPath, const EmbeddedFFmpeg::LibEntry& entry) {
    std::error_code ec;
    if (std::filesystem::exists(destPath, ec) && std::filesystem::file_size(destPath, ec) == entry.rawSize) {
        return true;
    }

    std::filesystem::path tmpPath = destPath;
    tmpPath += ".tmp";
    {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            Core::Logger::Error("FFmpegRuntime: Failed to open {} for writing", tmpPath.string());
            return false;
        }

        mz_stream stream{};
        stream.next_in = entry.compressedData;
        stream.avail_in = static_cast<unsigned int>(entry.compressedSize);
        if (mz_inflateInit(&stream) != MZ_OK) {
            Core::Logger::Error("FFmpegRuntime: Failed to init zlib stream for {}", entry.soname);
            out.close();
            std::filesystem::remove(tmpPath, ec);
            return false;
        }

        std::array<uint8_t, 65536> buf{};
        int rc = MZ_OK;
        std::size_t totalWritten = 0;
        bool writeFailed = false;
        while (rc == MZ_OK) {
            stream.next_out = buf.data();
            stream.avail_out = static_cast<unsigned int>(buf.size());
            rc = mz_inflate(&stream, MZ_NO_FLUSH);
            if (rc != MZ_OK && rc != MZ_STREAM_END) {
                break;
            }
            const std::size_t chunkBytes = buf.size() - static_cast<std::size_t>(stream.avail_out);
            if (chunkBytes > 0) {
                out.write(std::bit_cast<const char*>(buf.data()), static_cast<std::streamsize>(chunkBytes));
                if (!out.good()) {
                    writeFailed = true;
                    break;
                }
                totalWritten += chunkBytes;
            }
            if (rc == MZ_STREAM_END) {
                break;
            }
            if (stream.avail_in == 0 && chunkBytes == 0) {
                rc = MZ_DATA_ERROR;
                break;
            }
        }
        mz_inflateEnd(&stream);

        if (writeFailed) {
            Core::Logger::Error("FFmpegRuntime: Failed to write {}", tmpPath.string());
            out.close();
            std::filesystem::remove(tmpPath, ec);
            return false;
        }
        if (rc != MZ_STREAM_END || totalWritten != entry.rawSize) {
            Core::Logger::Error("FFmpegRuntime: Failed to decompress {}", entry.soname);
            out.close();
            std::filesystem::remove(tmpPath, ec);
            return false;
        }
    }

    std::filesystem::rename(tmpPath, destPath, ec);
    if (ec) {
        std::filesystem::remove(tmpPath, ec);
        if (!std::filesystem::exists(destPath, ec) || std::filesystem::file_size(destPath, ec) != entry.rawSize) {
            Core::Logger::Error("FFmpegRuntime: Failed to finalize {}", destPath.string());
            return false;
        }
    }
    return true;
}

template <typename FnPtr>
bool ResolveSymbol(const std::vector<void*>& handles, FnPtr& outPtr, const char* name) {
    void* sym = nullptr;
    for (void* handle : handles) {
        sym = dlsym(handle, name);
        if (sym != nullptr) {
            break;
        }
    }
    if (sym == nullptr) {
        sym = dlsym(RTLD_DEFAULT, name);
    }
    if (sym == nullptr) {
        Core::Logger::Error("FFmpegRuntime: Missing symbol '{}'", name);
        return false;
    }
    outPtr = std::bit_cast<std::decay_t<FnPtr>>(sym);
    return true;
}

void LoadImpl() noexcept {
    try {
        const auto libs = EmbeddedFFmpeg::GetLibraries();
        if (libs.empty()) {
            return;
        }

        const std::filesystem::path cacheDir = GetCacheDirectory();
        std::error_code ec;
        std::filesystem::create_directories(cacheDir, ec);
        if (ec) {
            Core::Logger::Error("FFmpegRuntime: Failed to create cache dir {}: {}", cacheDir.string(), ec.message());
            return;
        }

        std::vector<void*> handles;
        handles.reserve(libs.size());
        for (const auto& entry : libs) {
            const std::filesystem::path destPath = cacheDir / entry.soname;
            if (!EnsureExtracted(destPath, entry)) {
                return;
            }
            void* handle = dlopen(destPath.c_str(), RTLD_NOW | RTLD_GLOBAL);
            if (handle == nullptr) {
                const char* err = dlerror();
                Core::Logger::Error("FFmpegRuntime: dlopen failed for {}: {}", destPath.string(),
                                    err != nullptr ? err : "unknown error");
                return;
            }
            handles.push_back(handle);
        }

        Api api{};
        bool ok = true;
        ok = ResolveSymbol(handles, api.avformat_alloc_output_context2, "avformat_alloc_output_context2") && ok;
        ok = ResolveSymbol(handles, api.avio_open, "avio_open") && ok;
        ok = ResolveSymbol(handles, api.avformat_write_header, "avformat_write_header") && ok;
        ok = ResolveSymbol(handles, api.av_frame_alloc, "av_frame_alloc") && ok;
        ok = ResolveSymbol(handles, api.av_frame_get_buffer, "av_frame_get_buffer") && ok;
        ok = ResolveSymbol(handles, api.av_channel_layout_copy, "av_channel_layout_copy") && ok;
        ok = ResolveSymbol(handles, api.av_packet_alloc, "av_packet_alloc") && ok;
        ok = ResolveSymbol(handles, api.sws_getContext, "sws_getContext") && ok;
        ok = ResolveSymbol(handles, api.avcodec_find_encoder_by_name, "avcodec_find_encoder_by_name") && ok;
        ok = ResolveSymbol(handles, api.avcodec_find_encoder, "avcodec_find_encoder") && ok;
        ok = ResolveSymbol(handles, api.avformat_new_stream, "avformat_new_stream") && ok;
        ok = ResolveSymbol(handles, api.avcodec_alloc_context3, "avcodec_alloc_context3") && ok;
        ok = ResolveSymbol(handles, api.av_dict_set, "av_dict_set") && ok;
        ok = ResolveSymbol(handles, api.avcodec_open2, "avcodec_open2") && ok;
        ok = ResolveSymbol(handles, api.av_dict_free, "av_dict_free") && ok;
        ok = ResolveSymbol(handles, api.avcodec_free_context, "avcodec_free_context") && ok;
        ok = ResolveSymbol(handles, api.avcodec_parameters_from_context, "avcodec_parameters_from_context") && ok;
        ok = ResolveSymbol(handles, api.av_audio_fifo_alloc, "av_audio_fifo_alloc") && ok;
        ok = ResolveSymbol(handles, api.av_frame_make_writable, "av_frame_make_writable") && ok;
        ok = ResolveSymbol(handles, api.sws_scale, "sws_scale") && ok;
        ok = ResolveSymbol(handles, api.sws_freeContext, "sws_freeContext") && ok;
        ok = ResolveSymbol(handles, api.av_audio_fifo_write, "av_audio_fifo_write") && ok;
        ok = ResolveSymbol(handles, api.av_audio_fifo_size, "av_audio_fifo_size") && ok;
        ok = ResolveSymbol(handles, api.av_frame_unref, "av_frame_unref") && ok;
        ok = ResolveSymbol(handles, api.av_audio_fifo_read, "av_audio_fifo_read") && ok;
        ok = ResolveSymbol(handles, api.avcodec_send_frame, "avcodec_send_frame") && ok;
        ok = ResolveSymbol(handles, api.avcodec_receive_packet, "avcodec_receive_packet") && ok;
        ok = ResolveSymbol(handles, api.av_packet_rescale_ts, "av_packet_rescale_ts") && ok;
        ok = ResolveSymbol(handles, api.av_interleaved_write_frame, "av_interleaved_write_frame") && ok;
        ok = ResolveSymbol(handles, api.av_packet_unref, "av_packet_unref") && ok;
        ok = ResolveSymbol(handles, api.av_samples_set_silence, "av_samples_set_silence") && ok;
        ok = ResolveSymbol(handles, api.av_frame_free, "av_frame_free") && ok;
        ok = ResolveSymbol(handles, api.av_write_trailer, "av_write_trailer") && ok;
        ok = ResolveSymbol(handles, api.avio_closep, "avio_closep") && ok;
        ok = ResolveSymbol(handles, api.avformat_free_context, "avformat_free_context") && ok;
        ok = ResolveSymbol(handles, api.av_packet_free, "av_packet_free") && ok;
        ok = ResolveSymbol(handles, api.av_audio_fifo_free, "av_audio_fifo_free") && ok;

        if (!ok) {
            return;
        }
        s_api = api;
        s_loaded = true;
    } catch (...) {
        s_loaded = false;
    }
}

}  // namespace

bool EnsureLoaded() noexcept {
    std::call_once(s_loadOnce, LoadImpl);
    return s_loaded;
}

bool IsAvailable() noexcept {
    return !EmbeddedFFmpeg::GetLibraries().empty();
}

const Api& GetApi() noexcept {
    return s_api;
}

}  // namespace Frontend::FFmpegRuntime
