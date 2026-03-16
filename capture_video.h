#ifndef CAPTURE_VIDEO_H
#define CAPTURE_VIDEO_H

#include "common.h"

// 初始化摄像头设备
// @param device: 摄像头设备路径，如 "/dev/video0"
// @return 0 成功，-1 失败
int video_capture_init(const char *device);

// 启动视频采集线程
// @param queue: 指向视频队列的指针，采集的帧会放入此队列
// @return 0 成功，-1 失败
int video_capture_start(VideoQueue *queue);

// 停止视频采集线程（等待线程结束）
void video_capture_stop(void);

#endif // CAPTURE_VIDEO_H
