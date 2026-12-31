#include "Frontend/FFmpegEncoder.h"
#include "Frontend/FFmpegRuntime.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/Platform/PlatformUtils.h"
#include "Hardware/Core/Logger.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <string_view>

namespace {

int ResolveAudioFrameSize(const AVCodecContext* codecCtx) noexcept {
    return codecCtx->frame_size != 0 ? codecCtx->frame_size : Frontend::FFmpegPolicy::kFallbackAudioFrameSize;
}

AVFrame* AllocateVideoFrame(const Frontend::FFmpegRuntime::Api& av, AVCodecContext* codecCtx) {
    AVFrame* frame = av.av_frame_alloc();
    if (frame != nullptr) {
        frame->format = codecCtx->pix_fmt;
        frame->width = codecCtx->width;
        frame->height = codecCtx->height;
        av.av_frame_get_buffer(frame, 32);
    }
    return frame;
}

}  // namespace

struct FFmpegEncoder::CliState {};

FFmpegEncoder::FFmpegEncoder() = default;

FFmpegEncoder::~FFmpegEncoder() {
    Finalize();
}

bool FFmpegEncoder::IsAvailable() noexcept {
    return Frontend::FFmpegRuntime::IsAvailable();
}

bool FFmpegEncoder::Initialize(const Control::MediaExportConfig& config) {
    Frontend::Platform::EnsureVideoEncoderDependencies();
    if (!Frontend::FFmpegRuntime::EnsureLoaded()) {
        return false;
    }
    const auto& av = Frontend::FFmpegRuntime::GetApi();

    this->rawWidth = config.rawWidth;
    this->rawHeight = config.rawHeight;
    this->processedWidth = config.processedWidth;
    this->processedHeight = config.processedHeight;
    this->audioFormat = config.audioFormat;
    this->isMp4 = (config.format == Control::VideoFormat::MP4);
    this->shouldRecordRaw = config.recordRaw;
    this->shouldRecordProcessed = config.recordProcessed;
    this->nextAudioPts = 0;

    const char* formatName = nullptr;
    if (config.type == Control::RecordingType::Audio) {
        if (config.audioFormat == Control::AudioFormat::FLAC) {
            formatName = "flac";
        } else if (config.audioFormat == Control::AudioFormat::OPUS) {
            formatName = "opus";
        }
    } else {
        formatName = (config.format == Control::VideoFormat::MP4) ? "mp4" : "matroska";
    }
    av.avformat_alloc_output_context2(&fmtCtx, nullptr, formatName, config.filename.c_str());
    if (fmtCtx == nullptr && config.type == Control::RecordingType::Audio &&
        config.audioFormat == Control::AudioFormat::OPUS) {
        av.avformat_alloc_output_context2(&fmtCtx, nullptr, "ogg", config.filename.c_str());
    }
    if (fmtCtx == nullptr) {
        Core::Logger::Error("MediaExporter: Failed to allocate format context for {}", formatName != nullptr ? formatName : "unknown");
        return false;
    }

    if (config.type != Control::RecordingType::Audio) {
        if (shouldRecordRaw) {
            if (!SetupVideoStream(&videoStreamRaw, &videoCodecCtxRaw, rawWidth, rawHeight,
                                  std::string(Frontend::FFmpegPolicy::kTrackRawVideo), true)) {
                return false;
            }
        }

        if (shouldRecordProcessed) {
            const std::string_view trackName = (config.type == Control::RecordingType::SIDWindow)
                                                   ? Frontend::FFmpegPolicy::kTrackSidViewer
                                                   : Frontend::FFmpegPolicy::kTrackProcessedVideo;
            if (!SetupVideoStream(&videoStreamProcessed, &videoCodecCtxProcessed, processedWidth, processedHeight,
                                  std::string(trackName), !shouldRecordRaw)) {
                return false;
            }
        }
    }

    if (!SetupAudioStream(AudioParams{config.sampleRate, config.channels, config.bitDepth})) {
        return false;
    }

    if (((fmtCtx->oformat->flags & AVFMT_NOFILE) == 0) &&
        (av.avio_open(&fmtCtx->pb, config.filename.c_str(), AVIO_FLAG_WRITE) < 0)) {
        Core::Logger::Error("MediaExporter: Could not open output file");
        return false;
    }

    if (av.avformat_write_header(fmtCtx, nullptr) < 0) {
        Core::Logger::Error("MediaExporter: Error writing header");
        return false;
    }
    headerWritten = true;

    if (config.type != Control::RecordingType::Audio) {
        if (shouldRecordRaw) {
            SetupSwsContext(&swsCtxRaw, rawWidth, rawHeight, videoCodecCtxRaw);
            frameRaw = AllocateVideoFrame(av, videoCodecCtxRaw);
        }

        if (shouldRecordProcessed) {
            SetupSwsContext(&swsCtxProcessed, processedWidth, processedHeight, videoCodecCtxProcessed);
            frameProcessed = AllocateVideoFrame(av, videoCodecCtxProcessed);
        }
    }

    if (audioCodecCtx != nullptr) {
        audioFrame = av.av_frame_alloc();
        if (audioFrame != nullptr) {
            audioFrame->nb_samples = ResolveAudioFrameSize(audioCodecCtx);
            audioFrame->format = audioCodecCtx->sample_fmt;
            av.av_channel_layout_copy(&audioFrame->ch_layout, &audioCodecCtx->ch_layout);
            audioFrame->sample_rate = audioCodecCtx->sample_rate;
            if (av.av_frame_get_buffer(audioFrame, 0) < 0) {
                av.av_frame_free(&audioFrame);
            }
        }
    }

    pkt = av.av_packet_alloc();
    if (pkt == nullptr) {
        return false;
    }

    return true;
}

void FFmpegEncoder::SetupSwsContext(SwsContext** ctx, int srcW, int srcH, AVCodecContext* codecCtx) {
    const auto& av = Frontend::FFmpegRuntime::GetApi();
    *ctx = av.sws_getContext(srcW, srcH, AV_PIX_FMT_RGBA,
                             codecCtx->width, codecCtx->height, codecCtx->pix_fmt,
                             SWS_POINT, nullptr, nullptr, nullptr);
}

bool FFmpegEncoder::SetupVideoStream(AVStream** outStream, AVCodecContext** outCodecCtx, int texWidth, int texHeight, const std::string& trackName, bool isDefault) {
    const auto& av = Frontend::FFmpegRuntime::GetApi();
    const AVCodec* codec = nullptr;

    auto tryByName = [&av, &codec](const char* name) {
        if (codec == nullptr) {
            codec = av.avcodec_find_encoder_by_name(name);
        }
    };
    auto tryById = [&av, &codec](AVCodecID id) {
        if (codec == nullptr) {
            codec = av.avcodec_find_encoder(id);
        }
    };

    const std::span<const std::string_view> candidates =
        isMp4 ? std::span<const std::string_view>(Frontend::FFmpegPolicy::kMp4VideoEncoders)
              : std::span<const std::string_view>(Frontend::FFmpegPolicy::kMkvVideoEncoders);
    for (const std::string_view name : candidates) {
        if (name == "mpeg4") {
            continue;
        }
        tryByName(std::string(name).c_str());
        if (name == "libopenh264") {
            tryById(AV_CODEC_ID_H264);
        }
    }
    tryById(AV_CODEC_ID_MPEG4);

    if (codec == nullptr) {
        Core::Logger::Error("MediaExporter: No supported video encoder found");
        return false;
    }

    Core::Logger::Info("MediaExporter: Using video encoder '{}'", codec->name != nullptr ? codec->name : "unknown");

    *outStream = av.avformat_new_stream(fmtCtx, codec);
    if (*outStream == nullptr) {
        return false;
    }

    *outCodecCtx = av.avcodec_alloc_context3(codec);
    if (*outCodecCtx == nullptr) {
        return false;
    }

    int encW = (texWidth + 1) & ~1;
    int encH = (texHeight + 1) & ~1;

    (*outCodecCtx)->width = encW;
    (*outCodecCtx)->height = encH;
    (*outCodecCtx)->time_base = {.num = 1, .den = Frontend::kRecordingFps};
    (*outStream)->time_base = (*outCodecCtx)->time_base;
    (*outCodecCtx)->framerate = {.num = Frontend::kRecordingFps, .den = 1};
    (*outCodecCtx)->gop_size = Frontend::FFmpegPolicy::kVideoGopSize;
    (*outCodecCtx)->max_b_frames = 0;
    (*outCodecCtx)->thread_count = 2;
    (*outCodecCtx)->pix_fmt = AV_PIX_FMT_YUV420P;

    if ((fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) != 0) {
        (*outCodecCtx)->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    av.av_dict_set(&(*outStream)->metadata, "title", trackName.c_str(), 0);
    (*outStream)->disposition = isDefault ? AV_DISPOSITION_DEFAULT : 0;

    AVDictionary* param = nullptr;
    const bool isX264 = (codec->name != nullptr && std::string_view(codec->name) == "libx264");
    if (isX264) {
        av.av_dict_set(&param, "crf", std::string(Frontend::FFmpegPolicy::kX264Crf).c_str(), 0);
        av.av_dict_set(&param, "preset", std::string(Frontend::FFmpegPolicy::kX264Preset).c_str(), 0);
        av.av_dict_set(&param, "tune", std::string(Frontend::FFmpegPolicy::kX264Tune).c_str(), 0);
    } else {
        (*outCodecCtx)->bit_rate = Frontend::FFmpegPolicy::kFallbackVideoBitrate;
    }

    if (av.avcodec_open2(*outCodecCtx, codec, &param) < 0) {
        Core::Logger::Error("MediaExporter: avcodec_open2 failed for {}", trackName);
        av.av_dict_free(&param);
        av.avcodec_free_context(outCodecCtx);
        return false;
    }
    av.av_dict_free(&param);

    av.avcodec_parameters_from_context((*outStream)->codecpar, *outCodecCtx);
    return true;
}

bool FFmpegEncoder::SetupAudioStream(const AudioParams& params) {
    const auto& av = Frontend::FFmpegRuntime::GetApi();
    const AVCodec* codec = nullptr;
    if (audioFormat == Control::AudioFormat::FLAC) {
        codec = av.avcodec_find_encoder(AV_CODEC_ID_FLAC);
    } else {
        codec = av.avcodec_find_encoder_by_name("libopus");
        if (codec == nullptr) {
            codec = av.avcodec_find_encoder(AV_CODEC_ID_OPUS);
        }
    }

    if (codec == nullptr) {
        Core::Logger::Error("MediaExporter: Audio encoder not found");
        return false;
    }

    audioStream = av.avformat_new_stream(fmtCtx, codec);
    if (audioStream == nullptr) {
        return false;
    }

    audioCodecCtx = av.avcodec_alloc_context3(codec);
    if (audioCodecCtx == nullptr) {
        return false;
    }

    audioCodecCtx->sample_rate = params.sampleRate;
    audioCodecCtx->sample_fmt = AV_SAMPLE_FMT_S16;

    if (audioFormat == Control::AudioFormat::OPUS) {
        audioCodecCtx->sample_fmt = AV_SAMPLE_FMT_FLT;
        audioCodecCtx->bit_rate = Frontend::FFmpegPolicy::kOpusBitrate;
    } else {
        audioCodecCtx->compression_level = Frontend::FFmpegPolicy::kFlacCompressionLevel;
    }

    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    av.av_channel_layout_copy(&audioCodecCtx->ch_layout, &stereo);
    audioCodecCtx->time_base = {.num = 1, .den = params.sampleRate};
    audioStream->time_base = audioCodecCtx->time_base;

    if ((fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) != 0) {
        audioCodecCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    if (av.avcodec_open2(audioCodecCtx, codec, nullptr) < 0) {
        Core::Logger::Error("MediaExporter: avcodec_open2 failed for audio encoder");
        av.avcodec_free_context(&audioCodecCtx);
        return false;
    }

    av.avcodec_parameters_from_context(audioStream->codecpar, audioCodecCtx);

    audioFifo = av.av_audio_fifo_alloc(audioCodecCtx->sample_fmt, audioCodecCtx->ch_layout.nb_channels, 1);
    return true;
}

void FFmpegEncoder::ProcessVideoFrame(const VideoFrameData& vData) {
    const auto& av = Frontend::FFmpegRuntime::GetApi();
    if (shouldRecordRaw && frameRaw != nullptr) {
        av.av_frame_make_writable(frameRaw);
        const std::array<const uint8_t*, 1> rawSrc = {vData.rawPixels.data()};
        const std::array<int, 1> rawStride = {vData.rawW * 4};
        av.sws_scale(swsCtxRaw, rawSrc.data(), rawStride.data(), 0, vData.rawH, frameRaw->data, frameRaw->linesize);
        frameRaw->pts = vData.pts;
        SendAndDrainPackets(frameRaw, videoCodecCtxRaw, videoStreamRaw);
    }

    if (shouldRecordProcessed && frameProcessed != nullptr) {
        av.av_frame_make_writable(frameProcessed);
        const std::array<const uint8_t*, 1> procSrc = {vData.processedPixels.data()};
        const std::array<int, 1> procStride = {vData.processedW * 4};

        if (vData.processedW != processedWidth || vData.processedH != processedHeight) {
            if (swsCtxProcessed != nullptr) {
                av.sws_freeContext(swsCtxProcessed);
            }
            SetupSwsContext(&swsCtxProcessed, vData.processedW, vData.processedH, videoCodecCtxProcessed);
            processedWidth = vData.processedW;
            processedHeight = vData.processedH;
        }

        av.sws_scale(swsCtxProcessed, procSrc.data(), procStride.data(), 0, vData.processedH, frameProcessed->data,
                     frameProcessed->linesize);
        frameProcessed->pts = vData.pts;
        SendAndDrainPackets(frameProcessed, videoCodecCtxProcessed, videoStreamProcessed);
    }
}

void FFmpegEncoder::ProcessAudioData(std::span<const int16_t> aData) {
    if (audioCodecCtx == nullptr || audioFifo == nullptr || audioFrame == nullptr || aData.empty()) {
        return;
    }

    const auto& av = Frontend::FFmpegRuntime::GetApi();
    const int codecChannels = audioCodecCtx->ch_layout.nb_channels;
    const int numSamplesPerChannel = static_cast<int>(aData.size());

    if (audioCodecCtx->sample_fmt == AV_SAMPLE_FMT_FLT) {
        audioFloatScratch.clear();
        audioFloatScratch.reserve(aData.size() * static_cast<size_t>(codecChannels));
        for (int16_t sampleS16 : aData) {
            const float sampleF = std::clamp(static_cast<float>(sampleS16) / 32767.0F, -1.0F, 1.0F);
            for (int ch = 0; ch < codecChannels; ++ch) {
                audioFloatScratch.push_back(sampleF);
            }
        }
        void* fifoPtr = audioFloatScratch.data();
        av.av_audio_fifo_write(audioFifo, &fifoPtr, numSamplesPerChannel);
    } else {
        audioS16Scratch.clear();
        audioS16Scratch.reserve(aData.size() * static_cast<size_t>(codecChannels));
        for (int16_t sampleS16 : aData) {
            for (int ch = 0; ch < codecChannels; ++ch) {
                audioS16Scratch.push_back(sampleS16);
            }
        }
        void* fifoPtr = audioS16Scratch.data();
        av.av_audio_fifo_write(audioFifo, &fifoPtr, numSamplesPerChannel);
    }

    const int frameSize = ResolveAudioFrameSize(audioCodecCtx);

    while (av.av_audio_fifo_size(audioFifo) >= frameSize) {
        if (av.av_frame_make_writable(audioFrame) < 0) {
            break;
        }

        void* audioDst = audioFrame->data[0];
        av.av_audio_fifo_read(audioFifo, &audioDst, frameSize);
        audioFrame->pts = nextAudioPts;
        nextAudioPts += frameSize;
        SendAndDrainPackets(audioFrame, audioCodecCtx, audioStream);
    }
}

void FFmpegEncoder::SendAndDrainPackets(AVFrame* frame, AVCodecContext* codecCtx, AVStream* stream) {
    const auto& av = Frontend::FFmpegRuntime::GetApi();
    if (pkt != nullptr && av.avcodec_send_frame(codecCtx, frame) >= 0) {
        while (av.avcodec_receive_packet(codecCtx, pkt) >= 0) {
            av.av_packet_rescale_ts(pkt, codecCtx->time_base, stream->time_base);
            pkt->stream_index = stream->index;
            av.av_interleaved_write_frame(fmtCtx, pkt);
            av.av_packet_unref(pkt);
        }
    }
}

void FFmpegEncoder::Finalize() {
    const auto& av = Frontend::FFmpegRuntime::GetApi();
    if (fmtCtx != nullptr) {
        if (videoCodecCtxRaw != nullptr) {
            SendAndDrainPackets(nullptr, videoCodecCtxRaw, videoStreamRaw);
        }
        if (videoCodecCtxProcessed != nullptr) {
            SendAndDrainPackets(nullptr, videoCodecCtxProcessed, videoStreamProcessed);
        }

        if (audioCodecCtx != nullptr) {
            if (audioFifo != nullptr) {
                const int frameSize = ResolveAudioFrameSize(audioCodecCtx);
                while (av.av_audio_fifo_size(audioFifo) > 0) {
                    int remaining = av.av_audio_fifo_size(audioFifo);
                    int toRead = std::min(remaining, frameSize);
                    AVFrame* padFrame = av.av_frame_alloc();
                    if (padFrame == nullptr) {
                        break;
                    }
                    padFrame->nb_samples = frameSize;
                    padFrame->format = audioCodecCtx->sample_fmt;
                    padFrame->sample_rate = audioCodecCtx->sample_rate;
                    av.av_channel_layout_copy(&padFrame->ch_layout, &audioCodecCtx->ch_layout);
                    if (av.av_frame_get_buffer(padFrame, 0) >= 0) {
                        av.av_samples_set_silence(padFrame->data, 0, frameSize,
                                                  audioCodecCtx->ch_layout.nb_channels,
                                                  audioCodecCtx->sample_fmt);
                        void* audioDst = padFrame->data[0];
                        av.av_audio_fifo_read(audioFifo, &audioDst, toRead);
                        padFrame->pts = nextAudioPts;
                        nextAudioPts += frameSize;
                        SendAndDrainPackets(padFrame, audioCodecCtx, audioStream);
                    }
                    av.av_frame_free(&padFrame);
                }
            }
            SendAndDrainPackets(nullptr, audioCodecCtx, audioStream);
        }

        if (headerWritten) {
            av.av_write_trailer(fmtCtx);
            headerWritten = false;
        }

        if ((fmtCtx->oformat->flags & AVFMT_NOFILE) == 0) {
            av.avio_closep(&fmtCtx->pb);
        }
        av.avformat_free_context(fmtCtx);
        fmtCtx = nullptr;
    }

    if (frameRaw != nullptr)       { av.av_frame_free(&frameRaw); }
    if (frameProcessed != nullptr) { av.av_frame_free(&frameProcessed); }
    if (audioFrame != nullptr)     { av.av_frame_free(&audioFrame); }
    if (pkt != nullptr)            { av.av_packet_free(&pkt); }

    if (videoCodecCtxRaw != nullptr)       { av.avcodec_free_context(&videoCodecCtxRaw); }
    if (videoCodecCtxProcessed != nullptr) { av.avcodec_free_context(&videoCodecCtxProcessed); }
    if (audioCodecCtx != nullptr)          { av.avcodec_free_context(&audioCodecCtx); }

    if (swsCtxRaw != nullptr)       { av.sws_freeContext(swsCtxRaw);       swsCtxRaw = nullptr; }
    if (swsCtxProcessed != nullptr) { av.sws_freeContext(swsCtxProcessed); swsCtxProcessed = nullptr; }

    if (audioFifo != nullptr) { av.av_audio_fifo_free(audioFifo); audioFifo = nullptr; }
}
