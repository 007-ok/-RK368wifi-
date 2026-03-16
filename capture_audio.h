#ifndef CAPTURE_AUDIO_H
#define CAPTURE_AUDIO_H

#include "common.h"
#include <alsa/asoundlib.h>

// 初始化音频设备
// @param device: ALSA 设备名称，如 "hw:0"
// @return 0 成功，-1 失败
int audio_capture_init(const char *device);

// 启动音频采集线程
// @param queue: 指向音频队列的指针
// @return 0 成功，-1 失败
int audio_capture_start(AudioQueue *queue);

// 停止音频采集线程
void audio_capture_stop(void);

#endif // CAPTURE_AUDIO_H
