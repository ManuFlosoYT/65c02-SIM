#pragma once

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/samplefmt.h>
}

namespace Frontend::FFmpegRuntime {

struct Api {
    decltype(&::avformat_alloc_output_context2) avformat_alloc_output_context2 = nullptr;
    decltype(&::avio_open) avio_open = nullptr;
    decltype(&::avformat_write_header) avformat_write_header = nullptr;
    decltype(&::av_frame_alloc) av_frame_alloc = nullptr;
    decltype(&::av_frame_get_buffer) av_frame_get_buffer = nullptr;
    decltype(&::av_channel_layout_copy) av_channel_layout_copy = nullptr;
    decltype(&::av_packet_alloc) av_packet_alloc = nullptr;
    decltype(&::sws_getContext) sws_getContext = nullptr;
    decltype(&::avcodec_find_encoder_by_name) avcodec_find_encoder_by_name = nullptr;
    decltype(&::avcodec_find_encoder) avcodec_find_encoder = nullptr;
    decltype(&::avformat_new_stream) avformat_new_stream = nullptr;
    decltype(&::avcodec_alloc_context3) avcodec_alloc_context3 = nullptr;
    decltype(&::av_dict_set) av_dict_set = nullptr;
    decltype(&::avcodec_open2) avcodec_open2 = nullptr;
    decltype(&::av_dict_free) av_dict_free = nullptr;
    decltype(&::avcodec_free_context) avcodec_free_context = nullptr;
    decltype(&::avcodec_parameters_from_context) avcodec_parameters_from_context = nullptr;
    decltype(&::av_audio_fifo_alloc) av_audio_fifo_alloc = nullptr;
    decltype(&::av_frame_make_writable) av_frame_make_writable = nullptr;
    decltype(&::sws_scale) sws_scale = nullptr;
    decltype(&::sws_freeContext) sws_freeContext = nullptr;
    decltype(&::av_audio_fifo_write) av_audio_fifo_write = nullptr;
    decltype(&::av_audio_fifo_size) av_audio_fifo_size = nullptr;
    decltype(&::av_frame_unref) av_frame_unref = nullptr;
    decltype(&::av_audio_fifo_read) av_audio_fifo_read = nullptr;
    decltype(&::avcodec_send_frame) avcodec_send_frame = nullptr;
    decltype(&::avcodec_receive_packet) avcodec_receive_packet = nullptr;
    decltype(&::av_packet_rescale_ts) av_packet_rescale_ts = nullptr;
    decltype(&::av_interleaved_write_frame) av_interleaved_write_frame = nullptr;
    decltype(&::av_packet_unref) av_packet_unref = nullptr;
    decltype(&::av_samples_set_silence) av_samples_set_silence = nullptr;
    decltype(&::av_frame_free) av_frame_free = nullptr;
    decltype(&::av_write_trailer) av_write_trailer = nullptr;
    decltype(&::avio_closep) avio_closep = nullptr;
    decltype(&::avformat_free_context) avformat_free_context = nullptr;
    decltype(&::av_packet_free) av_packet_free = nullptr;
    decltype(&::av_audio_fifo_free) av_audio_fifo_free = nullptr;
};

bool EnsureLoaded() noexcept;
bool IsAvailable() noexcept;
const Api& GetApi() noexcept;

}  // namespace Frontend::FFmpegRuntime
