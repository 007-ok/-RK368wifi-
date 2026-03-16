
#include "common.h"
#include <time.h>

// 辅助函数：获取超时时间（毫秒）
static struct timespec get_timeout_ms(int ms) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (ms % 1000) * 1000000;
    if (ts.tv_nsec >= 1000000000) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000;
    }
    return ts;
}

// 初始化视频队列
void video_queue_init(VideoQueue *q)
{
    q->head = q->tail = q->count = 0;
    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->not_empty, NULL);
    pthread_cond_init(&q->not_full, NULL);
}

// 向视频队列中推入一帧（如果队列满则等待）
void video_queue_push(VideoQueue *q, VideoFrame *frame)
{
    pthread_mutex_lock(&q->mutex);
    // 如果队列已满，等待直到有空闲空间或程序退出
    while (q->count >= VIDEO_BUFFER_SIZE && g_running)
    {
        struct timespec timeout = get_timeout_ms(100);
        int ret = pthread_cond_timedwait(&q->not_full, &q->mutex, &timeout);
        if (ret == ETIMEDOUT) {
            continue;               // 超时后重新检查条件
        } else if (ret != 0) {
            break;                   // 其他错误
        }
    }
    // 如果程序退出，释放帧并返回
    if (!g_running) {
        pthread_mutex_unlock(&q->mutex);
        free(frame->data);
        free(frame);
        return;
    }
    q->buffer[q->tail] = frame;                  // 放入队尾
    q->tail = (q->tail + 1) % VIDEO_BUFFER_SIZE; // 尾指针移动
    q->count++;
    pthread_cond_signal(&q->not_empty); // 唤醒可能等待的消费者
    pthread_mutex_unlock(&q->mutex);
}

// 从视频队列中取出一帧（如果队列为空则等待）
VideoFrame *video_queue_pop(VideoQueue *q)
{
    pthread_mutex_lock(&q->mutex);
    // 如果队列为空且程序仍在运行，等待数据
    while (q->count == 0 && g_running)
    {
        struct timespec timeout = get_timeout_ms(100);
        int ret = pthread_cond_timedwait(&q->not_empty, &q->mutex, &timeout);
        if (ret == ETIMEDOUT) {
            continue;               // 超时后重新检查条件
        } else if (ret != 0) {
            break;                   // 其他错误
        }
    }
    // 如果程序退出或队列为空，返回 NULL
    if (!g_running || q->count == 0) {
        pthread_mutex_unlock(&q->mutex);
        return NULL;
    }
    VideoFrame *frame = q->buffer[q->head];
    q->head = (q->head + 1) % VIDEO_BUFFER_SIZE;
    q->count--;
    pthread_cond_signal(&q->not_full); // 唤醒可能等待的生产者
    pthread_mutex_unlock(&q->mutex);
    return frame;
}

// 释放视频队列（释放所有未消费帧）
void video_queue_free(VideoQueue *q)
{
    pthread_mutex_lock(&q->mutex);
    while (q->count > 0)
    {
        VideoFrame *frame = q->buffer[q->head];
        free(frame->data); // 释放帧数据
        free(frame);       // 释放帧结构
        q->head = (q->head + 1) % VIDEO_BUFFER_SIZE;
        q->count--;
    }
    pthread_mutex_unlock(&q->mutex);
    pthread_mutex_destroy(&q->mutex);
    pthread_cond_destroy(&q->not_empty);
    pthread_cond_destroy(&q->not_full);
}

// 音频队列操作函数，逻辑与视频队列类似，但类型不同
void audio_queue_init(AudioQueue *q)
{
    q->head = q->tail = q->count = 0;
    pthread_mutex_init(&q->mutex, NULL);
    pthread_cond_init(&q->not_empty, NULL);
    pthread_cond_init(&q->not_full, NULL);
}

void audio_queue_push(AudioQueue *q, AudioFrame *frame)
{
    pthread_mutex_lock(&q->mutex);
    while (q->count >= AUDIO_BUFFER_SIZE && g_running)
    {
        struct timespec timeout = get_timeout_ms(100);
        int ret = pthread_cond_timedwait(&q->not_full, &q->mutex, &timeout);
        if (ret == ETIMEDOUT) {
            continue;               // 超时后重新检查条件
        } else if (ret != 0) {
            break;                   // 其他错误
        }
    }
    // 如果程序退出，释放帧并返回
    if (!g_running) {
        pthread_mutex_unlock(&q->mutex);
        free(frame->data);
        free(frame);
        return;
    }
    q->buffer[q->tail] = frame;
    q->tail = (q->tail + 1) % AUDIO_BUFFER_SIZE;
    q->count++;
    pthread_cond_signal(&q->not_empty);
    pthread_mutex_unlock(&q->mutex);
}

AudioFrame *audio_queue_pop(AudioQueue *q)
{
    pthread_mutex_lock(&q->mutex);
    while (q->count == 0 && g_running)
    {
        struct timespec timeout = get_timeout_ms(100);
        int ret = pthread_cond_timedwait(&q->not_empty, &q->mutex, &timeout);
        if (ret == ETIMEDOUT) {
            continue;               // 超时后重新检查条件
        } else if (ret != 0) {
            break;                   // 其他错误
        }
    }
    if (!g_running || q->count == 0)
    {
        pthread_mutex_unlock(&q->mutex);
        return NULL;
    }
    AudioFrame *frame = q->buffer[q->head];
    q->head = (q->head + 1) % AUDIO_BUFFER_SIZE;
    q->count--;
    pthread_cond_signal(&q->not_full);
    pthread_mutex_unlock(&q->mutex);
    return frame;
}

void audio_queue_free(AudioQueue *q)
{
    pthread_mutex_lock(&q->mutex);
    while (q->count > 0)
    {
        AudioFrame *frame = q->buffer[q->head];
        free(frame->data);
        free(frame);
        q->head = (q->head + 1) % AUDIO_BUFFER_SIZE;
        q->count--;
    }
    pthread_mutex_unlock(&q->mutex);
    pthread_mutex_destroy(&q->mutex);
    pthread_cond_destroy(&q->not_empty);
    pthread_cond_destroy(&q->not_full);
}
