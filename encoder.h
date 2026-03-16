#ifndef ENCODER_H
#define ENCODER_H

#include "common.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>

// 编码器结构体（封装了音视频编码器和输出上下文）
typedef struct
{
    AVFormatContext *oc;       // 主输出上下文（FLV 封装格式）
    AVStream *video_st;        // 视频流
    AVStream *audio_st;        // 音频流
    AVCodecContext *video_enc; // 视频编码器上下文
    AVCodecContext *audio_enc; // 音频编码器上下文
    SwrContext *swr;           // 音频重采样器（S16 -> FLTP）
    int64_t video_pts;         // 下一个视频帧的 PTS（基于帧计数）
    int64_t audio_pts;         // 下一个音频帧的 PTS（基于采样点）
    
    // 多输出支持
    int num_outputs;                    // 输出数量
    OutputType output_types[MAX_OUTPUTS]; // 每个输出的类型
    AVFormatContext *file_oc;          // 本地文件输出上下文
} Encoder;

// 初始化编码器（打开输出 URL）
// @param enc: 编码器结构指针
// @param url: 输出 URL（支持 RTMP、文件等）
// @return 0 成功，-1 失败
int encoder_init(Encoder *enc, const char *url);

// 单独初始化本地文件输出（用于同时推流 + 存文件）
// @param enc: 编码器结构指针
// @param file_path: 本地文件路径
// @return 0 成功，-1 失败
int encoder_init_file(Encoder *enc, const char *file_path);

// 编码一帧视频（从队列读取帧）
int encoder_encode_video(Encoder *enc, VideoQueue *vq);

// 编码一帧音频（从队列读取帧）
int encoder_encode_audio(Encoder *enc, AudioQueue *aq);

// 清理编码器资源（刷新缓冲区、写文件尾、释放内存）
void encoder_cleanup(Encoder *enc);

#endif // ENCODER_H
