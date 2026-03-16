
#ifndef COMMON_H
#define COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <errno.h>

// 视频参数
#define VIDEO_WIDTH 640                  // 视频宽度
#define VIDEO_HEIGHT 480                 // 视频高度
#define VIDEO_FPS 15                     // 视频帧率
#define VIDEO_PIX_FMT AV_PIX_FMT_YUV420P // 目标像素格式
#define VIDEO_BUFFER_SIZE 3              // 视频缓冲区大小（降低以减少延迟）

// 音频参数
#define AUDIO_SAMPLE_RATE 44100        // 音频采样率
#define AUDIO_CHANNELS 1               // 声道数（单声道）
#define AUDIO_FORMAT AV_SAMPLE_FMT_S16 // 采集音频格式：ALSA 支持的 S16_LE
#define AUDIO_FRAME_SAMPLES 1024       // 每帧采样点数（对应 ALSA 周期大小）
#define AUDIO_BUFFER_SIZE 5            // 音频缓冲区大小（降低以减少延迟）

// RTMP 地址：默认，可修改为其他地址
#define RTMP_URL "rtmp://192.168.123.196/live/stream"

// 输出类型
typedef enum {
    OUTPUT_TYPE_RTMP,
    OUTPUT_TYPE_RTSP,
    OUTPUT_TYPE_FILE
} OutputType;

// 最大输出数量（支持多路输出）
#define MAX_OUTPUTS 3

// 视频帧数据结构
typedef struct
{
    uint8_t *data; // YUV420P 数据指针
    size_t size;   // 数据大小（字节）
    int64_t pts;   // 表示时间戳（单位：帧），即第几帧
} VideoFrame;

// 音频帧数据结构
typedef struct
{
    uint8_t *data;  // PCM 数据指针（单声道模式）
    size_t size;    // 数据大小（字节）
    int nb_samples; // 采样点数
    int64_t pts;    // 表示时间戳（单位：采样点），即第几个采样点
} AudioFrame;

// 线程全局变量：视频队列
typedef struct
{
    VideoFrame *buffer[VIDEO_BUFFER_SIZE]; // 队列大小指针数组
    int head;                              // 读指针
    int tail;                              // 写指针
    int count;                             // 当前元素数量
    pthread_mutex_t mutex;                 // 互斥锁
    pthread_cond_t not_empty;              // 非空条件变量
    pthread_cond_t not_full;               // 非满条件变量
} VideoQueue;

// 线程全局变量：音频队列
typedef struct
{
    AudioFrame *buffer[AUDIO_BUFFER_SIZE];
    int head;
    int tail;
    int count;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
} AudioQueue;

// 视频队列操作函数
void video_queue_init(VideoQueue *q);
void video_queue_push(VideoQueue *q, VideoFrame *frame);
VideoFrame *video_queue_pop(VideoQueue *q);
void video_queue_free(VideoQueue *q);

void audio_queue_init(AudioQueue *q);
void audio_queue_push(AudioQueue *q, AudioFrame *frame);
AudioFrame *audio_queue_pop(AudioQueue *q);
void audio_queue_free(AudioQueue *q);

// 全局运行标志（退出信号）
extern volatile int g_running;

#endif // COMMON_H
