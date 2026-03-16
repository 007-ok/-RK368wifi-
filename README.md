# WIFI 视频推流项目

## 问题修复说明

### 已修复的问题：

#### 1. **没有声音的问题**
- **原因**：音频 PTS 计算和时间基设置不够准确
- **解决**：
  - 确保音频 PTS 以采样点数为单位正确递增
  - 使用 `av_interleaved_write_frame` 保证音视频交错写入
  - 提高音频比特率到 96kbps 改善音质

#### 2. **高延迟问题**
- **原因**：
  - 缓冲区过大（原视频 5 帧 + 音频 10 帧）
  - GOP 设置不合理
  - 缺少编码器低延迟优化
- **解决**：
  - 减小缓冲区：视频 3 帧 + 音频 5 帧
  - 调整 GOP 为 30（2 秒一个关键帧）
  - 添加 H.264 `zerolatency` tune 选项
  - 使用 `ultrafast` preset 减少编码延迟

### VLC 播放优化建议

#### 方法 1：命令行启动（推荐）
```bash
vlc rtmp://你的 IP 地址/live/stream --network-caching=100 --live-caching=100
```

#### 方法 2：GUI 设置
1. 打开 VLC → 媒体 → 打开网络串流
2. 输入 RTMP 地址
3. 点击"显示更多选项"
4. 设置"缓存 (ms)"为 100-300
5. 勾选"在 RTSP 会话中使用 RTP over RTSP"
6. 点击播放

#### 方法 3：高级优化
编辑 VLC 配置文件 (`~/.config/vlc/vlcreg`):
```
:network-caching=100
:live-caching=100
:rtsp-tcp
```

### 测试步骤

1. **启动推流程序**：
```bash
./your_program /dev/video0 hw:0 rtmp://你的IP 地址/live/stream
```

2. **观察关键帧输出**：
   - 程序会打印 "Keyframe sent" 信息
   - 确认关键帧正常发送（每 2 秒一次）

3. **VLC 拉流测试**：
```bash
vlc rtmp://你的IP 地址/live/stream --network-caching=100
```

4. **检查音频**：
   - VLC 中按 `Ctrl+J` 查看编解码器信息
   - 确认有音频流（AAC, 44100 Hz, 单声道）

### 进一步优化建议

如果还需要更低延迟：

1. **降低分辨率**：改为 320x240
```c
#define VIDEO_WIDTH 320
#define VIDEO_HEIGHT 240
```

2. **提高帧率**：改为 20fps
```c
#define VIDEO_FPS 20
```

3. **进一步减小缓冲**：
```c
#define VIDEO_BUFFER_SIZE 2
#define AUDIO_BUFFER_SIZE 3
```

4. **使用 ffplay 替代 VLC**（延迟更低）：
```bash
ffplay -fflags nobuffer -framedrop rtmp://你的 IP 地址/live/stream
```

### 常见问题排查

#### Q1: 还是没有声音？
- 检查 ALSA 设备是否正确：`arecord -L`
- 确认音频采集线程正常运行
- 检查 swr_convert 返回值

#### Q2: 延迟仍然很高？
- 确认 GOP 大小生效（观察关键帧打印）
- 检查网络带宽是否足够
- 尝试降低视频比特率

#### Q3: 画面卡顿？
- 增加视频比特率到 1000000
- 降低分辨率或帧率
- 检查 CPU 使用率（ultrafast preset 会增加码率）

### 性能指标

优化后的预期性能：
- **端到端延迟**：300-800ms（取决于网络）
- **音频同步**：±50ms
- **CPU 占用**：~30% (取决于分辨率和帧率)
