
#include "encoder.h"
#include <libavutil/imgutils.h>
#include <libavutil/samplefmt.h>
#include <stdbool.h>

// 初始化文件输出
static int init_file_output(Encoder *enc, const char *filename)
{
    int ret;
    
    // 根据文件扩展名确定格式
    const char *format = NULL;
    if (strstr(filename, ".mp4")) {
        format = "mp4";
    } else if (strstr(filename, ".flv")) {
        format = "flv";
    } else if (strstr(filename, ".mkv")) {
        format = "matroska";
    } else if (strstr(filename, ".avi")) {
        format = "avi";
    }
    
    // 创建文件输出上下文
    avformat_alloc_output_context2(&enc->file_oc, NULL, format, filename);
    if (!enc->file_oc)
    {
        fprintf(stderr, "Could not create file output context\n");
        return -1;
    }

    // 复制视频流参数到文件输出
    AVStream *in_video = enc->video_st;
    AVStream *out_video = avformat_new_stream(enc->file_oc, NULL);
    if (!out_video) {
        fprintf(stderr, "Failed to allocate video stream for file\n");
        return -1;
    }
    ret = avcodec_parameters_copy(out_video->codecpar, in_video->codecpar);
    if (ret < 0) {
        fprintf(stderr, "Failed to copy video codec parameters: %s\n", av_err2str(ret));
        return -1;
    }
    out_video->time_base = in_video->time_base;
    out_video->codecpar->codec_tag = 0;

    // 复制音频流参数到文件输出
    AVStream *in_audio = enc->audio_st;
    AVStream *out_audio = avformat_new_stream(enc->file_oc, NULL);
    if (!out_audio) {
        fprintf(stderr, "Failed to allocate audio stream for file\n");
        return -1;
    }
    ret = avcodec_parameters_copy(out_audio->codecpar, in_audio->codecpar);
    if (ret < 0) {
        fprintf(stderr, "Failed to copy audio codec parameters: %s\n", av_err2str(ret));
        return -1;
    }
    out_audio->time_base = in_audio->time_base;
    out_audio->codecpar->codec_tag = 0;

    // 打开输出文件
    if (!(enc->file_oc->oformat->flags & AVFMT_NOFILE))
    {
        if ((ret = avio_open(&enc->file_oc->pb, filename, AVIO_FLAG_WRITE)) < 0)
        {
            fprintf(stderr, "Could not open output file '%s': %s\n", filename, av_err2str(ret));
            return -1;
        }
    }

    // 写入文件头
    AVDictionary *opts = NULL;
    if (format && strcmp(format, "mp4") == 0) {


        // 使用 faststart 将 moov 移到文件开头，便于播放和恢复
        av_dict_set(&opts, "movflags", "faststart", 0);
    }
    if ((ret = avformat_write_header(enc->file_oc, &opts)) < 0)
    {
        fprintf(stderr, "Error writing header to file: %s\n", av_err2str(ret));
        av_dict_free(&opts);
        return -1;
    }
    av_dict_free(&opts);

    printf("File output initialized: %s\n", filename);
    return 0;
}

// 单独初始化本地文件输出（用于同时推流 + 存文件）
int encoder_init_file(Encoder *enc, const char *file_path)
{
    if (!enc || !file_path) return -1;
    return init_file_output(enc, file_path);
}

int encoder_init(Encoder *enc, const char *url)
{
    int ret;
    bool is_file_output = false;
    const char *output_url = url;
    const char *file_path = NULL;

    // 初始化编码器结构
    memset(enc, 0, sizeof(Encoder));
    enc->num_outputs = 1;
    enc->output_types[0] = OUTPUT_TYPE_RTMP;
    enc->file_oc = NULL;

    // 检查是否为文件输出
    if (strncmp(url, "file:", 5) == 0) {
        file_path = url + 5;  // 跳过 "file:" 前缀
        is_file_output = true;
    } else {
        // 检查常见文件扩展名
        const char *ext = strrchr(url, '.');
        if (ext && (strcmp(ext, ".mp4") == 0 || strcmp(ext, ".flv") == 0 || 
                   strcmp(ext, ".mkv") == 0 || strcmp(ext, ".avi") == 0)) {
            file_path = url;
            is_file_output = true;
        }
    }

    // 如果是文件输出，标记类型并准备双重输出
    if (is_file_output) {
        enc->output_types[0] = OUTPUT_TYPE_FILE;
        // 对于文件输出，仍然创建RTMP上下文用于内部处理
        output_url = file_path;
    }

    // 创建主输出上下文（FLV格式，用于内部处理）
    avformat_alloc_output_context2(&enc->oc, NULL, "flv", output_url);
    if (!enc->oc) {
        fprintf(stderr, "Could not create output context\n");
        return -1;
    }

    // 创建视频流
    AVCodec *video_codec = avcodec_find_encoder(AV_CODEC_ID_H264);
    if (!video_codec) {
        fprintf(stderr, "H.264 encoder not found\n");
        goto fail;
    }
    enc->video_st = avformat_new_stream(enc->oc, NULL);
    if (!enc->video_st) {
        fprintf(stderr, "Failed to allocate video stream\n");
        goto fail;
    }
    enc->video_enc = avcodec_alloc_context3(video_codec);
    if (!enc->video_enc) {
        fprintf(stderr, "Failed to allocate video codec context\n");
        goto fail;
    }
    enc->video_st->id = enc->oc->nb_streams - 1;

    // 视频编码器参数设置
    enc->video_enc->codec_id = AV_CODEC_ID_H264;
    enc->video_enc->bit_rate = 800000;
    enc->video_enc->width = VIDEO_WIDTH;
    enc->video_enc->height = VIDEO_HEIGHT;
    enc->video_enc->time_base = (AVRational){1, VIDEO_FPS};
    enc->video_st->time_base = enc->video_enc->time_base;
    enc->video_enc->framerate = (AVRational){VIDEO_FPS, 1};
    enc->video_enc->gop_size = 30;
    enc->video_enc->pix_fmt = AV_PIX_FMT_YUV420P;
    enc->video_enc->max_b_frames = 0;
    
    // H.264 特定优化
    av_opt_set(enc->video_enc->priv_data, "preset", "ultrafast", 0);
    av_opt_set(enc->video_enc->priv_data, "tune", "zerolatency", 0);

    if (enc->oc->oformat->flags & AVFMT_GLOBALHEADER)
        enc->video_enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

    // 打开视频编码器
    if ((ret = avcodec_open2(enc->video_enc, video_codec, NULL)) < 0) {
        fprintf(stderr, "Cannot open video encoder: %s\n", av_err2str(ret));
        goto fail;
    }
    avcodec_parameters_from_context(enc->video_st->codecpar, enc->video_enc);

    // 创建音频流
    AVCodec *audio_codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
    if (!audio_codec) {
        fprintf(stderr, "AAC encoder not found\n");
        goto fail;
    }
    enc->audio_st = avformat_new_stream(enc->oc, NULL);
    if (!enc->audio_st) {
        fprintf(stderr, "Failed to allocate audio stream\n");
        goto fail;
    }
    enc->audio_enc = avcodec_alloc_context3(audio_codec);
    if (!enc->audio_enc) {
        fprintf(stderr, "Failed to allocate audio codec context\n");
        goto fail;
    }
    enc->audio_st->id = enc->oc->nb_streams - 1;

    // 音频编码器参数设置
    enc->audio_enc->sample_fmt = AV_SAMPLE_FMT_FLTP;
    enc->audio_enc->bit_rate = 96000;
    enc->audio_enc->sample_rate = AUDIO_SAMPLE_RATE;
    enc->audio_enc->channel_layout = AV_CH_LAYOUT_MONO;
    enc->audio_enc->channels = AUDIO_CHANNELS;
    enc->audio_enc->time_base = (AVRational){1, AUDIO_SAMPLE_RATE};
    enc->audio_st->time_base = enc->audio_enc->time_base;
    
    // AAC 特定优化
    av_opt_set(enc->audio_enc->priv_data, "aac_coder", "twoloop", 0);
    av_opt_set(enc->audio_enc->priv_data, "strictness", "-2", 0);

    if (enc->oc->oformat->flags & AVFMT_GLOBALHEADER)
        enc->audio_enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

    // 打开音频编码器
    if ((ret = avcodec_open2(enc->audio_enc, audio_codec, NULL)) < 0) {
        fprintf(stderr, "Cannot open audio encoder: %s\n", av_err2str(ret));
        goto fail;
    }
    avcodec_parameters_from_context(enc->audio_st->codecpar, enc->audio_enc);

    // 初始化重采样器
    enc->swr = swr_alloc();
    if (!enc->swr) {
        fprintf(stderr, "Failed to allocate resampler\n");
        goto fail;
    }
    av_opt_set_int(enc->swr, "in_channel_count", AUDIO_CHANNELS, 0);
    av_opt_set_int(enc->swr, "in_sample_rate", AUDIO_SAMPLE_RATE, 0);
    av_opt_set_sample_fmt(enc->swr, "in_sample_fmt", AV_SAMPLE_FMT_S16, 0);
    av_opt_set_int(enc->swr, "out_channel_count", AUDIO_CHANNELS, 0);
    av_opt_set_int(enc->swr, "out_sample_rate", AUDIO_SAMPLE_RATE, 0);
    av_opt_set_sample_fmt(enc->swr, "out_sample_fmt", AV_SAMPLE_FMT_FLTP, 0);
    if (swr_init(enc->swr) < 0) {
        fprintf(stderr, "swr_init failed\n");
        goto fail;
    }

    // 打开输出
    if (!(enc->oc->oformat->flags & AVFMT_NOFILE)) {
        if ((ret = avio_open(&enc->oc->pb, output_url, AVIO_FLAG_WRITE)) < 0) {
            fprintf(stderr, "Cannot open output URL: %s\n", av_err2str(ret));
            goto fail;
        }
    }

    // 写入封装头
    if ((ret = avformat_write_header(enc->oc, NULL)) < 0) {
        fprintf(stderr, "Error writing header: %s\n", av_err2str(ret));
        goto fail;
    }

    // 如果是文件输出，初始化文件输出
    if (is_file_output && file_path) {
        ret = init_file_output(enc, file_path);
        if (ret < 0) {
            fprintf(stderr, "Warning: Failed to initialize file output\n");
            // 文件输出失败不影响主流程
        }
    }

    enc->video_pts = 0;
    enc->audio_pts = 0;
    return 0;

fail:
    // 清理失败时分配的资源
    encoder_cleanup(enc);
    return -1;
}

int encoder_encode_video(Encoder *enc, VideoQueue *vq)
{
    // 从队列取一帧视频（阻塞）
    VideoFrame *frame_data = video_queue_pop(vq);
    if (!frame_data)
        return -1; // 快速退出检查：空数据表示结束

    // 创建 AVFrame 并填充数据
    AVFrame *frame = av_frame_alloc();
    if (!frame) {
        fprintf(stderr, "Failed to allocate AVFrame for video\n");
        free(frame_data->data);
        free(frame_data);
        return -1;
    }
    
    frame->format = AV_PIX_FMT_YUV420P;
    frame->width = VIDEO_WIDTH;
    frame->height = VIDEO_HEIGHT;
    int ret = av_frame_get_buffer(frame, 32); // 分配缓存
    if (ret < 0) {
        fprintf(stderr, "Could not allocate frame data\n");
        av_frame_free(&frame);
        free(frame_data->data);
        free(frame_data);
        return -1;
    }

    // 复制 YUV 数据（注意平面）
    int y_size = VIDEO_WIDTH * VIDEO_HEIGHT;
    memcpy(frame->data[0], frame_data->data, y_size);
    memcpy(frame->data[1], frame_data->data + y_size, y_size / 4);
    memcpy(frame->data[2], frame_data->data + y_size + y_size / 4, y_size / 4);

    // PTS 计算：使用帧率作为时间基
    frame->pts = enc->video_pts++; 

    // 发送到编码器
    ret = avcodec_send_frame(enc->video_enc, frame);
    av_frame_free(&frame); // 发送后即可释放

    if (ret < 0)
    {
        fprintf(stderr, "Error sending video frame: %s\n", av_err2str(ret));
        return -1;
    }

    // 接收编码后的包（可能一次发送产生多个包，循环接收）
    AVPacket pkt;
    av_init_packet(&pkt);
    pkt.data = NULL;
    pkt.size = 0;

    while (ret >= 0)
    {
        ret = avcodec_receive_packet(enc->video_enc, &pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            break; // 需要更多帧或结束
        }
        else if (ret < 0)
        {
            fprintf(stderr, "Error encoding video: %s\n", av_err2str(ret));
            return -1;
        }
        // 转换时间基到输出流
        av_packet_rescale_ts(&pkt, enc->video_enc->time_base, enc->video_st->time_base);
        pkt.stream_index = enc->video_st->index;
        
        // 验证时间戳有效性（必须在写入前检查）
        if (pkt.pts == AV_NOPTS_VALUE) {
            fprintf(stderr, "Warning: Video packet has no PTS, setting to 0\n");
            pkt.pts = 0;
        }
        if (pkt.dts == AV_NOPTS_VALUE) {
            pkt.dts = pkt.pts;
        }
        
        // 设置关键帧标志（重要！）
        if (pkt.flags & AV_PKT_FLAG_KEY)
        {
            printf("Keyframe sent, pts=%ld, dts=%ld\n", pkt.pts, pkt.dts);
        }
        
        // 如果有文件输出，先创建引用并转换时间基（在主输出之前）
        if (enc->file_oc && enc->file_oc->nb_streams > 0) {
            AVPacket file_pkt;
            av_init_packet(&file_pkt);
            
            // 使用 av_packet_ref 引用原包数据
            if (av_packet_ref(&file_pkt, &pkt) >= 0) {
                // 立即转换时间基到文件输出
                av_packet_rescale_ts(&file_pkt, 
                                     enc->video_st->time_base,
                                     enc->file_oc->streams[0]->time_base);
                file_pkt.stream_index = 0;
                
                // 验证文件包的时间戳
                if (file_pkt.pts == AV_NOPTS_VALUE) {
                    fprintf(stderr, "Error: File video packet has no PTS after rescale! Setting to 0\n");
                    file_pkt.pts = 0;
                }
                if (file_pkt.dts == AV_NOPTS_VALUE) {
                    file_pkt.dts = file_pkt.pts;
                }
                
                // 写入文件输出
                av_interleaved_write_frame(enc->file_oc, &file_pkt);
                av_packet_unref(&file_pkt);
            } else {
                fprintf(stderr, "Failed to reference video packet for file output\n");
            }
        }
        
        // 写入主输出（RTMP/RTSP）
        av_interleaved_write_frame(enc->oc, &pkt);
        
        av_packet_unref(&pkt);
    }

    // 释放采集帧
    free(frame_data->data);
    free(frame_data);
    return 0;
}

int encoder_encode_audio(Encoder *enc, AudioQueue *aq)
{
    // 快速退出检查：如果音频队列为空，则直接返回
    AudioFrame *frame_data = audio_queue_pop(aq);
    if (!frame_data)
        return -1;

    // 创建 AVFrame（目标格式 FLTP）
    AVFrame *frame = av_frame_alloc();
    frame->format = AV_SAMPLE_FMT_FLTP;
    frame->channel_layout = AV_CH_LAYOUT_MONO;
    frame->sample_rate = AUDIO_SAMPLE_RATE;
    frame->nb_samples = frame_data->nb_samples;
    av_frame_get_buffer(frame, 0);

    // 重采样：S16 整数 -> FLTP 浮点
    // 注意输入是交错模式，所以只有一个指针 input[0]
    const uint8_t *input[1] = {frame_data->data};
    uint8_t *output[1] = {frame->data[0]}; // FLTP 只有一个平面（单声道）
    int converted = swr_convert(enc->swr, output, frame->nb_samples,
                                input, frame->nb_samples);
    if (converted < 0)
    {
        fprintf(stderr, "swr_convert failed\n");
        av_frame_free(&frame);
        free(frame_data->data);
        free(frame_data);
        return -1;
    }

    // PTS 计算：以采样点数为单位
    frame->pts = enc->audio_pts;
    enc->audio_pts += frame_data->nb_samples;

    int ret = avcodec_send_frame(enc->audio_enc, frame);
    av_frame_free(&frame);

    if (ret < 0)
    {
        fprintf(stderr, "Error sending audio frame: %s\n", av_err2str(ret));
        return -1;
    }

    AVPacket pkt;
    av_init_packet(&pkt);
    pkt.data = NULL;
    pkt.size = 0;

    while (ret >= 0)
    {
        ret = avcodec_receive_packet(enc->audio_enc, &pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            break;
        }
        else if (ret < 0)
        {
            fprintf(stderr, "Error encoding audio: %s\n", av_err2str(ret));
            return -1;
        }
        // 时间基转换
        av_packet_rescale_ts(&pkt, enc->audio_enc->time_base, enc->audio_st->time_base);
        pkt.stream_index = enc->audio_st->index;
        
        // 验证音频时间戳
        if (pkt.pts == AV_NOPTS_VALUE) {
            fprintf(stderr, "Warning: Audio packet has no PTS, setting to 0\n");
            pkt.pts = 0;
        }
        if (pkt.dts == AV_NOPTS_VALUE) {
            pkt.dts = pkt.pts;
        }
        
        // 如果有文件输出，先创建引用并转换时间基（在主输出之前）
        if (enc->file_oc && enc->file_oc->nb_streams > 1) {
            AVPacket file_pkt;
            av_init_packet(&file_pkt);
            
            // 使用 av_packet_ref 引用原包数据
            if (av_packet_ref(&file_pkt, &pkt) >= 0) {
                // 立即转换时间基到文件输出
                av_packet_rescale_ts(&file_pkt, 
                                     enc->audio_st->time_base,
                                     enc->file_oc->streams[1]->time_base);
                file_pkt.stream_index = 1;
                
                // 验证文件包的时间戳
                if (file_pkt.pts == AV_NOPTS_VALUE) {
                    fprintf(stderr, "Error: File audio packet has no PTS after rescale! Setting to 0\n");
                    file_pkt.pts = 0;
                }
                if (file_pkt.dts == AV_NOPTS_VALUE) {
                    file_pkt.dts = file_pkt.pts;
                }
                
                // 写入文件输出
                av_interleaved_write_frame(enc->file_oc, &file_pkt);
                av_packet_unref(&file_pkt);
            } else {
                fprintf(stderr, "Failed to reference audio packet for file output\n");
            }
        }
        
        // 写入主输出（RTMP/RTSP）
        av_interleaved_write_frame(enc->oc, &pkt);
        
        av_packet_unref(&pkt);
    }

    free(frame_data->data);
    free(frame_data);
    return 0;
}

void encoder_cleanup(Encoder *enc)
{
    // 发送 NULL 帧以获取剩余数据包
    if (enc->video_enc)
    {
        avcodec_send_frame(enc->video_enc, NULL);
        AVPacket pkt;
        av_init_packet(&pkt);
        while (avcodec_receive_packet(enc->video_enc, &pkt) >= 0)
        {
            av_packet_rescale_ts(&pkt, enc->video_enc->time_base, enc->video_st->time_base);
            pkt.stream_index = enc->video_st->index;
            
            // 验证时间戳
            if (pkt.pts == AV_NOPTS_VALUE) {
                fprintf(stderr, "Cleanup: Video packet has no PTS\n");
                pkt.pts = 0;
            }
            if (pkt.dts == AV_NOPTS_VALUE) {
                pkt.dts = pkt.pts;
            }
            
            // 同时写入文件输出（在主输出之前）
            if (enc->file_oc && enc->file_oc->nb_streams > 0) {
                AVPacket file_pkt;
                av_init_packet(&file_pkt);
                if (av_packet_ref(&file_pkt, &pkt) >= 0) {
                    av_packet_rescale_ts(&file_pkt, 
                                         enc->video_st->time_base,
                                         enc->file_oc->streams[0]->time_base);
                    file_pkt.stream_index = 0;
                    
                    if (file_pkt.pts == AV_NOPTS_VALUE) {
                        file_pkt.pts = 0;
                    }
                    if (file_pkt.dts == AV_NOPTS_VALUE) {
                        file_pkt.dts = file_pkt.pts;
                    }
                    
                    av_interleaved_write_frame(enc->file_oc, &file_pkt);
                    av_packet_unref(&file_pkt);
                }
            }
            
            av_interleaved_write_frame(enc->oc, &pkt);
            
            av_packet_unref(&pkt);
        }
    }
    if (enc->audio_enc)
    {
        avcodec_send_frame(enc->audio_enc, NULL);
        AVPacket pkt;
        av_init_packet(&pkt);
        while (avcodec_receive_packet(enc->audio_enc, &pkt) >= 0)
        {
            av_packet_rescale_ts(&pkt, enc->audio_enc->time_base, enc->audio_st->time_base);
            pkt.stream_index = enc->audio_st->index;
            
            // 验证时间戳
            if (pkt.pts == AV_NOPTS_VALUE) {
                fprintf(stderr, "Cleanup: Audio packet has no PTS\n");
                pkt.pts = 0;
            }
            if (pkt.dts == AV_NOPTS_VALUE) {
                pkt.dts = pkt.pts;
            }
            
            // 同时写入文件输出（在主输出之前）
            if (enc->file_oc && enc->file_oc->nb_streams > 1) {
                AVPacket file_pkt;
                av_init_packet(&file_pkt);
                if (av_packet_ref(&file_pkt, &pkt) >= 0) {
                    av_packet_rescale_ts(&file_pkt, 
                                         enc->audio_st->time_base,
                                         enc->file_oc->streams[1]->time_base);
                    file_pkt.stream_index = 1;
                    
                    if (file_pkt.pts == AV_NOPTS_VALUE) {
                        file_pkt.pts = 0;
                    }
                    if (file_pkt.dts == AV_NOPTS_VALUE) {
                        file_pkt.dts = file_pkt.pts;
                    }
                    
                    av_interleaved_write_frame(enc->file_oc, &file_pkt);
                    av_packet_unref(&file_pkt);
                }
            }
            
            av_interleaved_write_frame(enc->oc, &pkt);
            
            av_packet_unref(&pkt);
        }
    }

    // 写入文件尾（主输出）
    av_write_trailer(enc->oc);
    
    // 如果有文件输出，也写入文件尾并关闭
    if (enc->file_oc) {
        av_write_trailer(enc->file_oc);
        if (!(enc->file_oc->oformat->flags & AVFMT_NOFILE))
            avio_closep(&enc->file_oc->pb);
        avformat_free_context(enc->file_oc);
        enc->file_oc = NULL;
        printf("File output closed.\n");
    }

    // 释放资源
    if (enc->swr)
        swr_free(&enc->swr);
    if (enc->video_enc)
        avcodec_free_context(&enc->video_enc);
    if (enc->audio_enc)
        avcodec_free_context(&enc->audio_enc);
    if (!(enc->oc->oformat->flags & AVFMT_NOFILE))
        avio_closep(&enc->oc->pb);
    avformat_free_context(enc->oc);
}
