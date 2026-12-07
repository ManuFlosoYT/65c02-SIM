#include "Frontend/FFmpegRuntime.h"

namespace Frontend::FFmpegRuntime {

namespace {

const Api kDirectApi{
    .avformat_alloc_output_context2 = &::avformat_alloc_output_context2,
    .avio_open = &::avio_open,
    .avformat_write_header = &::avformat_write_header,
    .av_frame_alloc = &::av_frame_alloc,
    .av_frame_get_buffer = &::av_frame_get_buffer,
    .av_channel_layout_copy = &::av_channel_layout_copy,
    .av_packet_alloc = &::av_packet_alloc,
    .sws_getContext = &::sws_getContext,
    .avcodec_find_encoder_by_name = &::avcodec_find_encoder_by_name,
    .avcodec_find_encoder = &::avcodec_find_encoder,
    .avformat_new_stream = &::avformat_new_stream,
    .avcodec_alloc_context3 = &::avcodec_alloc_context3,
    .av_dict_set = &::av_dict_set,
    .avcodec_open2 = &::avcodec_open2,
    .av_dict_free = &::av_dict_free,
    .avcodec_free_context = &::avcodec_free_context,
    .avcodec_parameters_from_context = &::avcodec_parameters_from_context,
    .av_audio_fifo_alloc = &::av_audio_fifo_alloc,
    .av_frame_make_writable = &::av_frame_make_writable,
    .sws_scale = &::sws_scale,
    .sws_freeContext = &::sws_freeContext,
    .av_audio_fifo_write = &::av_audio_fifo_write,
    .av_audio_fifo_size = &::av_audio_fifo_size,
    .av_frame_unref = &::av_frame_unref,
    .av_audio_fifo_read = &::av_audio_fifo_read,
    .avcodec_send_frame = &::avcodec_send_frame,
    .avcodec_receive_packet = &::avcodec_receive_packet,
    .av_packet_rescale_ts = &::av_packet_rescale_ts,
    .av_interleaved_write_frame = &::av_interleaved_write_frame,
    .av_packet_unref = &::av_packet_unref,
    .av_samples_set_silence = &::av_samples_set_silence,
    .av_frame_free = &::av_frame_free,
    .av_write_trailer = &::av_write_trailer,
    .avio_closep = &::avio_closep,
    .avformat_free_context = &::avformat_free_context,
    .av_packet_free = &::av_packet_free,
    .av_audio_fifo_free = &::av_audio_fifo_free,
};

}  // namespace

bool EnsureLoaded() noexcept {
    return true;
}

bool IsAvailable() noexcept {
    return true;
}

const Api& GetApi() noexcept {
    return kDirectApi;
}

}  // namespace Frontend::FFmpegRuntime
