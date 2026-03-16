
#include "common.h"
#include "capture_video.h"
#include "capture_audio.h"
#include "encoder.h"

volatile int g_running = 1; // 全局运行标志，信号处理时会修改

// SIGINT 信号处理函数（Ctrl+C）
static void sigint_handler(int sig)
{
    (void)sig;
    g_running = 0;
    // 不再调用 pthread_cond_broadcast，避免死锁
}

int main(int argc, char *argv[])
{
    if (argc < 3)
    {
        fprintf(stderr, "Usage: %s <video-device> <audio-device> [output]\n", argv[0]);
        fprintf(stderr, "  output can be:\n");
        fprintf(stderr, "    - RTMP URL (default: %s)\n", RTMP_URL);
        fprintf(stderr, "    - file:/path/to/file.mp4 (save to local file)\n");
        fprintf(stderr, "    - Both: rtmp_url file:/path/to/file.mp4\n");
        return 1;
    }
    
    const char *video_dev = argv[1];
    const char *audio_dev = argv[2];
    const char *rtmp_url = NULL;
    const char *file_url = NULL;
    
    // 解析输出参数
    if (argc >= 4) {
        // 检查第一个输出参数
        if (strncmp(argv[3], "file:", 5) == 0) {
            // 只有文件输出
            file_url = argv[3] + 5; // 跳过 "file:" 前缀
            // 如果有第 5 个参数且是 RTMP地址
            if (argc >= 5 && (strncmp(argv[4], "rtmp://", 7) == 0 || strncmp(argv[4], "rtsp://", 7) == 0)) {
                rtmp_url = argv[4];
            }
        } else if (strncmp(argv[3], "rtmp://", 7) == 0 || strncmp(argv[3], "rtsp://", 7) == 0) {
            // RTMP/RTSP 推流
            rtmp_url = argv[3];
            // 检查是否有文件输出
            if (argc >= 5 && strncmp(argv[4], "file:", 5) == 0) {
                file_url = argv[4] + 5;
            }
        } else {
            // 默认作为 RTMP URL
            rtmp_url = argv[3];
        }
    }

    // 注册信号处理
    signal(SIGINT, sigint_handler);
    signal(SIGTSTP, sigint_handler);  // 让 Ctrl+Z 也执行相同操作

    // 初始化队列
    VideoQueue vq;
    AudioQueue aq;
    video_queue_init(&vq);
    audio_queue_init(&aq);

    // 初始化采集设备
    if (video_capture_init(video_dev) < 0)
    {
        fprintf(stderr, "Failed to init video capture\n");
        return 1;
    }
    if (audio_capture_init(audio_dev) < 0)
    {
        fprintf(stderr, "Failed to init audio capture\n");
        video_capture_stop(); // 释放已初始化的视频资源
        return 1;
    }

    // 启动采集线程
    if (video_capture_start(&vq) != 0)
    {
        fprintf(stderr, "Failed to start video capture\n");
        return 1;
    }
    if (audio_capture_start(&aq) != 0)
    {
        fprintf(stderr, "Failed to start audio capture\n");
        g_running = 0; // 准备退出
    }

    // 初始化编码器（推流部分）
    Encoder enc;
    const char *stream_url = rtmp_url ? rtmp_url : RTMP_URL;
    
    if (encoder_init(&enc, stream_url) < 0) {
        fprintf(stderr, "Failed to init encoder (streaming)\n");
        g_running = 0;
    } else {
        printf("Streaming output initialized: %s\n", stream_url);
    }

    // 如果需要本地文件输出，额外初始化
    if (g_running && file_url) {
        if (encoder_init_file(&enc, file_url) < 0) {
            fprintf(stderr, "Warning: Failed to initialize file output, continuing without file.\n");
        } else {
            printf("File output initialized: %s\n", file_url);
        }
    }
    
    printf("Output configuration:\n");
    if (rtmp_url) {
        printf("  - Streaming to: %s\n", rtmp_url);
    }
    if (file_url) {
        printf("  - Saving to file: %s\n", file_url);
    }

    // 主循环：不断编码音视频帧
    // 注意：这里的问题是音视频的 pop 都是阻塞的，所以不能简单地顺序调用两个函数
    // 否则可能会出现一个队列为空而另一个队列堆积的情况
    // 更好的方法是使用非阻塞的 pop 或者设置超时
    // 为简化实现，我们采用简单的轮询方式，但实际可能会有性能问题
    // 理想的方法是使用 select/poll 同时等待两个队列
    // 这里为了代码简洁，暂时使用简单方案

    while (g_running)
    {
        int encoded = 0;

        // 尝试编码一帧视频（如果队列为空会阻塞）
        // 注意：这里的阻塞可能导致音频队列堆积
        if (encoder_encode_video(&enc, &vq) < 0)
        {
            // 可能返回 -1 是因为 g_running 被设置为 0，退出循环
            break;
        }

        // 尝试编码一帧音频
        if (encoder_encode_audio(&enc, &aq) < 0)
        {
            break;
        }

        // 注意：这种顺序调用可能导致视频更快（因为视频帧率更高），音频滞后
    }

    // 等待采集线程结束
    video_capture_stop();
    audio_capture_stop();

    // 清理编码器（刷新剩余帧、写文件尾、释放内存）
    encoder_cleanup(&enc);

    // 释放队列中可能残留的数据
    video_queue_free(&vq);
    audio_queue_free(&aq);

    printf("Streaming finished.\n");
    return 0;
}
