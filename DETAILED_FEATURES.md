# 待实现功能详解 - 面试复盘文档

**版本**: v1.0  
**创建日期**: 2026-03-14  
**目的**: 为面试准备提供详细的技术实现方案和代码示例

---

## 目录

1. [RTSP 协议支持（FFmpeg 实现）](#1-rtsp 协议支持 ffmpeg 实现)
2. [ONVIF 协议兼容](#2-onvif 协议兼容)
3. [GB28181 标准支持](#3-gb28181 标准支持)
4. [陀螺仪防抖](#4-陀螺仪防抖)
5. [多分辨率帧率支持](#5-多分辨率帧率支持)
6. [特殊录制模式](#6-特殊录制模式)
7. [OSD 信息叠加](#7-osd 信息叠加)
8. [高像素拍照](#8-高像素拍照)
9. [多格式音频录音](#9-多格式音频录音)
10. [5G/WiFi 联网](#10-5gwifi 联网)
断网重连
---

## 1. RTSP 协议支持（FFmpeg 实现）

### 1.1 RTSP 协议概述

**什么是 RTSP？**
- **全称**: Real Time Streaming Protocol（实时流传输协议）
- **作用**: 控制音视频流的播放、暂停、录制等操作
- **特点**: 
  - 基于 TCP/UDP 传输（默认端口 554）
  - 支持 RTP/RTCP 协议传输媒体数据
  - 兼容 ONVIF、GB28181 等标准
  - 低延迟（200-400ms）

**RTSP vs RTMP 对比**:
| 特性 | RTSP | RTMP |
|------|------|------|
| **延迟** | 200-400ms | 300-800ms |
| **传输协议** | TCP/UDP | TCP only |
| **端口** | 554 | 1935 |
| **兼容性** | 更好（支持 ONVIF） | 较差（Adobe 私有） |
| **应用场景** | 监控、安防 | 直播、推流 |

**RTSP 工作流程**:
```
客户端                          服务器
  │                              │
  ├────── OPTIONS ──────────────▶│ 查询支持的方法
  │◀────── 200 OK ───────────────┤
  │                              │
  ├────── DESCRIBE ─────────────▶│ 获取媒体描述（SDP）
  │◀────── 200 OK (SDP) ─────────┤
  │                              │
  ├────── SETUP ────────────────▶│ 建立传输通道
  │◀────── 200 OK (RTP 端口) ────┤
  │                              │
  ├────── PLAY ─────────────────▶│ 开始播放
  │◀────── 200 OK ───────────────┤
  │◀────── RTP Packets ──────────┤ 持续发送数据
  │                              │
  ├────── TEARDOWN ─────────────▶│ 结束播放
  │◀────── 200 OK ───────────────┤
```

### 1.2 技术方案：FFmpeg + libavformat（无需 live555）⭐

**为什么选择 FFmpeg 实现？**
- ✅ **零额外依赖**: 只需 FFmpeg（项目已有），不需要 live555
- ✅ **代码简洁**: ~200 行核心代码，易于维护
- ✅ **本地测试方便**: VLC 直接拉流 `rtsp://localhost:554/live`
- ✅ **跨平台**: Linux/Windows/Mac通用
- ✅ **易于集成**: 复用现有 H.264/AAC编码器
- ✅ **面试加分**: 展示对 FFmpeg 的深度理解和灵活运用

**FFmpeg RTSP 服务器原理**:
```c
// 核心 API 流程
AVFormatContext *oc;

// 1. 创建输出上下文（RTSP 格式）
avformat_alloc_output_context2(&oc, NULL, "rtsp", NULL);

// 2. 打开 RTSP 服务器（监听 554 端口）
avio_open(&oc->pb, "rtsp://0.0.0.0:554/live", AVIO_FLAG_WRITE);

// 3. 写入头信息（发送 SDP 给客户端）
avformat_write_header(oc, NULL);

// 4. 发送音视频包
while (running) {
    AVPacket pkt;
    // ... 编码获取数据包 ...
    av_interleaved_write_frame(oc, &pkt);
}

// 5. 清理
av_write_trailer(oc);
avio_closep(&oc->pb);
avformat_free_context(oc);
```

### 1.3 完整实现代码

详见 FUNCTION_IMPLEMENTATION.md 第 2.1 节

---

## 2. ONVIF 协议兼容

### 2.1 ONVIF 协议概述

**什么是 ONVIF？**
- **全称**: Open Network Video Interface Forum（开放网络视频接口论坛）
- **作用**: 制定网络视频设备的全球标准化接口
- **核心优势**: 
  - ✅ **设备互联**: 不同厂商的设备可以互相通信
  - ✅ **即插即用**: 自动发现和配置设备
  - ✅ **统一管理**: 通过统一接口控制多个设备
  - ✅ **广泛应用**: 海康、大华、宇视等主流厂商都支持

**ONVIF 三大核心服务**:
| 服务类型 | 功能 | 常用接口 |
|---------|------|---------|
| **设备管理** (Device) | 设备信息、网络配置、系统设置 | GetDeviceInformation, GetNetworkInterfaces |
| **媒体服务** (Media) | 视频流配置、编码参数、OSD 叠加 | GetProfiles, GetStreamUri, CreateProfile |
| **PTZ 控制** | 云台转动、变焦、预置位 | ContinuousMove, GotoPreset, GetPresets |

### 2.2 技术方案：gSOAP 框架

**为什么选择 gSOAP？**
- ✅ **自动生成代码**: 从 WSDL 文件生成 C/C++代码，减少手工编码
- ✅ **跨平台**: Linux/Windows/macOS都支持
- ✅ **高性能**: C 语言实现，效率高于 Java/Python
- ✅ **成熟稳定**: 被广泛应用于商业产品
- ✅ **与 FFmpeg 集成**: 可以复用现有的编码器上下文

**安装依赖**:
```bash
# Ubuntu/Debian
sudo apt-get install gsoap libgsoap-dev

# 下载 ONVIF WSDL 文件
wget https://www.onvif.org/wp-content/uploads/2018/01/onvif.wsdl
wget https://www.onvif.org/wp-content/uploads/2018/01/device.wsdl
wget https://www.onvif.org/wp-content/uploads/2018/01/media.wsdl
wget https://www.onvif.org/wp-content/uploads/2018/01/ptz.wsdl
```

### 2.3 核心实现步骤

**步骤 1: 生成 ONVIF 代码**
```bash
#!/bin/bash
# generate_onvif.sh

# 清理旧文件
rm -f onvif_*.c onvif_*.h onvif_*.nsmap

# 导入 WSDL 文件
wsdl2h -o onvif.h device.wsdl media.wsdl ptz.wsdl

# 生成 gSOAP 代码
soapcpp2 -CL onvif.h

# 生成的文件:
# - soapH.h: 头文件
# - soapC.c: 序列化代码
# - soapClient.c: 客户端存根
# - soapServer.c: 服务器骨架
# - onvif.nsmap: 命名空间映射
```

**步骤 2: 实现设备信息服务**
```c
// __ns1__GetDeviceInformation - 返回设备信息
int __ns1__GetDeviceInformation(struct soap *soap, 
                                 struct _trt__GetDeviceInformation *req,
                                 struct _trt__GetDeviceInformationResponse *resp) {
    resp->Manufacturer = "Cema";
    resp->Model = "WIFI-Camera-V1";
    resp->FirmwareVersion = "1.0.0";
    resp->SerialNumber = "CEMA20260314001";
    resp->HardwareId = "RK3568-DEV";
    return SOAP_OK;
}
```

**步骤 3: 实现媒体配置服务**
```c
// __ns1__GetProfiles - 返回视频流配置
int __ns1__GetProfiles(struct soap *soap,
                       struct _trt__GetProfiles *req,
                       struct _trt__GetProfilesResponse *resp) {
    // 创建 Profile（包含视频源、编码配置）
    struct trt__Profile *profile = (struct trt__Profile*)soap_malloc(soap, sizeof(struct trt__Profile));
    profile->token = "Profile_1";
    profile->VideoSourceConfiguration->Name = "VideoSource";
    profile->VideoEncoderConfiguration->Encoding = TT__VIDEOENCODING_H264;
    profile->VideoEncoderConfiguration->Resolution.Width = 1920;
    profile->VideoEncoderConfiguration->Resolution.Height = 1080;
    
    resp->__sizeProfiles = 1;
    resp->Profiles = profile;
    return SOAP_OK;
}
```

**步骤 4: 实现获取 RTSP 流地址**
```c
// __ns1__GetStreamUri - 返回 RTSP 地址
int __ns1__GetStreamUri(struct soap *soap,
                        struct _trt__GetStreamUri *req,
                        struct _trt__GetStreamUriResponse *resp) {
    char *rtsp_url = (char*)soap_malloc(soap, 256);
    snprintf(rtsp_url, 256, "rtsp://%s:554/live", soap->local_ip);
    
    resp->MediaUri.Uri = rtsp_url;
    resp->MediaUri.InvalidAfterConnect = xsd__boolean__false;
    resp->MediaUri.Timeout = "PT30S";
    return SOAP_OK;
}
```

### 2.4 编译与测试

**Makefile 配置**:
```makefile
CC = gcc
CFLAGS = -Wall -O2
LDFLAGS = -lgsoap -lavformat -lavcodec -lavutil -lpthread -lm

# gSOAP 生成的文件
GSOAP_SRCS = soapC.c soapServer.c soapClient.c
GSOAP_OBJS = $(GSOAP_SRCS:.c=.o)

TARGET = streamer_onvif
SRCS = main.c capture_video.c encoder.c onvif_server.c $(GSOAP_SRCS)

all: $(TARGET)

$(TARGET): $(SRCS:.c=.o)
	$(CC) -o $@ $^ $(LDFLAGS)

# 生成 ONVIF 代码
generate:
	wsdl2h -o onvif.h device.wsdl media.wsdl ptz.wsdl
	soapcpp2 -CL onvif.h

clean:
	rm -f *.o $(TARGET) soap*.c soap*.h onvif*.nsmap
```

**测试工具**:
- **ONVIF Device Manager (ODM)**: Windows 下的 ONVIF 客户端
- **curl 手动测试**: 发送 SOAP 请求

### 2.5 面试回答要点

**Q: 如何实现 ONVIF 协议支持的？**

**A**:
> "我使用 gSOAP 框架实现了 ONVIF 协议，主要包含以下步骤：
> 
> 1. **代码生成**: 使用 `wsdl2h`和`soapcpp2` 从 WSDL 文件自动生成 C 代码
> 2. **核心服务实现**: 
>    - 设备管理：GetDeviceInformation 返回厂商、型号等信息
>    - 媒体服务：GetProfiles 提供视频流配置，GetStreamUri 返回 RTSP 地址
>    - PTZ 控制：ContinuousMove、GotoPreset 实现云台控制
> 3. **与 FFmpeg 集成**: 设计 OnvifEncoder 结构体，封装编码器和 ONVIF 上下文
> 4. **测试验证**: 使用 ONVIF Device Manager 进行兼容性测试
> 
> 这个实现展示了我在 Web Service 和音视频融合方面的能力。"

---

## 3. GB28181 标准支持

### 3.1 GB28181 协议概述

**什么是 GB28181？**
- **全称**: 《安全防范视频监控联网系统信息传输、交换、控制技术要求》
- **性质**: 中国公共安全行业标准（GA/T 标准）
- **应用场景**: 
  - ✅ **公安监控**: 天网工程、雪亮工程
  - ✅ **交通监控**: 高速公路、铁路、机场
  - ✅ **智慧城市**: 城市级视频监控平台
  - ✅ **应急指挥**: 跨部门视频资源共享

**GB28181 vs ONVIF 对比**:
| 特性 | GB28181 | ONVIF |
|------|---------|-------|
| **标准体系** | 中国国标 | 国际标准 |
| **信令协议** | SIP (RFC3261) | SOAP/HTTP |
| **媒体传输** | RTP/RTCP over UDP | RTP/RTSP |
| **设备编码** | 20 位数字编码 | UUID |
| **强制要求** | 国内安防项目 | 出口产品 |

**GB28181 工作流程**:
```
设备端                          SIP 平台
  │                              │
  ├────── REGISTER ─────────────▶│ 注册上线
  │◀────── 200 OK ───────────────┤
  │                              │
  ├────── SUBSCRIBE (Catalog) ──▶│ 订阅目录
  │◀────── NOTIFY (XML) ─────────┤ 上报设备列表
  │                              │
  ├────── INVITE (Play) ────────▶│ 请求播放
  │◀────── 200 OK (SDP) ─────────┤
  │                              │
  ├────── RTP Stream ───────────▶│ 推送视频流
```

### 3.2 技术方案：PJSIP 协议栈

**为什么选择 PJSIP？**
- ✅ **完整 SIP 实现**: 支持 RFC3261 及所有扩展
- ✅ **跨平台**: Linux/Windows/Android/iOS
- ✅ **高性能**: C 语言实现，支持并发数千路呼叫
- ✅ **成熟稳定**: 被广泛应用于商业 VoIP 产品

**安装依赖**:
```bash
# Ubuntu/Debian
sudo apt-get install libpjproject-dev

# 从源码编译
git clone https://github.com/pjsip/pjproject.git
cd pjproject
./configure --prefix=/usr/local
make dep && make && sudo make install
```

### 3.3 核心实现代码

**完整实现**: 见 FUNCTION_IMPLEMENTATION.md 第 2.3 节（已详细展开）

---

## 4. 陀螺仪防抖

### 4.1 技术原理

**为什么需要陀螺仪防抖？**
- **问题**: 手持或移动拍摄时，摄像头抖动导致画面模糊
- **传统方案**: 光学防抖（OIS），成本高、体积大
- **电子防抖（EIS）**: 通过算法补偿，成本低、灵活性强

**陀螺仪防抖原理**:
```
数据采集 → 卡尔曼滤波 → 角度计算 → 画面裁剪补偿
   ↓           ↓            ↓           ↓
MPU6050    消除噪声     俯仰/横滚角   裁剪边缘 10-20%
100-400Hz  互补滤波     精度±0.1°    保持分辨率
```

### 4.2 硬件选型与连接

**MPU6050 参数**:
| 参数 | 值 | 说明 |
|------|-----|------|
| **型号** | MPU6050 | InvenSense 出品 |
| **接口** | I2C | 最高 400kHz |
| **陀螺仪量程** | ±250/500/1000/2000°/s | 可编程 |
| **加速度计量程** | ±2/4/8/16g | 可编程 |
| **采样率** | 1kHz-8kHz | FIFO 缓冲 |

**RK3568 连接图**:
```
MPU6050      RK3568
───────      ──────
VCC    ───→  3.3V
GND    ───→  GND
SCL    ───→  I2C7_SCL (GPIO3_B3)
SDA    ───→  I2C7_SDA (GPIO3_B4)
INT    ───→  GPIO0_A5 (中断引脚)
```

### 4.3 核心算法实现

**卡尔曼滤波融合**:
```c
// 预测步骤
angle += gyro_y * dt;  // 角度 += 角速度 * 时间

// 更新步骤（互补滤波简化版）
angle = 0.98 * angle + 0.02 * angle_acc;
```

**完整实现**: 见 FUNCTION_IMPLEMENTATION.md 第 2.4 节（已详细展开）

---

## 5. 多分辨率帧率支持

### 5.1 需求分析

**应用场景**:
- **4K@20p**: 高质量录像，细节丰富
- **1080p@60p**: 流畅运动画面
- **720p@30p**: 平衡画质和带宽

**技术挑战**:
- 传感器原生分辨率固定（如 4800w 像素）
- 需要 ISP 进行缩放和帧率转换
- 编码器需要支持多档配置

### 5.2 技术方案

**方案一：V4L2 动态切换**
```c
// 修改 V4L2 设备配置
struct v4l2_format fmt;
fmt.fmt.pix.width = 1920;
fmt.fmt.pix.height = 1080;
fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUV420;

ioctl(video_fd, VIDIOC_S_FMT, &fmt);

// 调整帧率
struct v4l2_streamparm parm;
parm.parm.capture.timeperframe.numerator = 1;
parm.parm.capture.timeperframe.denominator = 60;

ioctl(video_fd, VIDIOC_S_PARM, &parm);
```

**方案二：libswscale 软件缩放**
```c
// 使用 sws_scale 进行缩放
SwsContext *sws_ctx = sws_getContext(
    src_width, src_height, src_format,
    dst_width, dst_height, dst_format,
    SWS_BICUBIC, NULL, NULL, NULL);

sws_scale(sws_ctx, src_data, src_linesize, 
          0, src_height, dst_data, dst_linesize);
```

### 5.3 实现示例

```c
// 多分辨率配置
typedef struct {
    int width;
    int height;
    int fps;
    const char* name;
} ResolutionConfig;

static ResolutionConfig resolutions[] = {
    {3840, 2160, 20, "4K"},
    {1920, 1080, 60, "1080p"},
    {1280, 720, 30, "720p"},
};

// 动态切换分辨率
int switch_resolution(int index) {
    if (index < 0 || index >= 3) return -1;
    
    ResolutionConfig *cfg = &resolutions[index];
    
    // 停止当前采集
    stop_video_capture();
    
    // 修改配置
    VIDEO_WIDTH = cfg->width;
    VIDEO_HEIGHT = cfg->height;
    VIDEO_FPS = cfg->fps;
    
    // 重新启动
    init_video_capture();
    
    printf("Switched to %s: %dx%d@%dfps\n", 
           cfg->name, cfg->width, cfg->height, cfg->fps);
    return 0;
}
```

---

## 6. 特殊录制模式

### 6.1 预录功能

**需求**: 按下录制键前 30 秒的画面也要保存

**实现**:
```c
// 环形缓冲区循环录制
#define PRE_RECORD_SECONDS 30
#define RING_BUFFER_SIZE (PRE_RECORD_SECONDS * VIDEO_FPS)

AVFrame *ring_buffer[RING_BUFFER_SIZE];
int ring_index = 0;
int is_recording = 0;

void video_capture_thread() {
    while (1) {
        AVFrame *frame = capture_frame();
        
        // 始终写入环形缓冲
        if (ring_buffer[ring_index]) {
            av_frame_free(&ring_buffer[ring_index]);
        }
        ring_buffer[ring_index] = frame;
        
        // 如果正在录制，同时写入文件
        if (is_recording) {
            save_to_file(frame);
        }
        
        ring_index = (ring_index + 1) % RING_BUFFER_SIZE;
    }
}

// 触发录制
void start_record() {
    is_recording = 1;
    
    // 先写入预录的 30 秒
    for (int i = 0; i < RING_BUFFER_SIZE; i++) {
        int idx = (ring_index + i) % RING_BUFFER_SIZE;
        save_to_file(ring_buffer[idx]);
    }
}
```

### 6.2 延录功能

**需求**: 按下停止键后继续录制 10 秒

**实现**:
```c
void stop_record() {
    is_recording = 0;
    
    // 延时 10 秒
    usleep(10 * 1000000);
    
    printf("Extended recording completed\n");
}
```

### 6.3 分段录像

**需求**: 每 5 分钟自动分割文件

**实现**:
```c
#define SEGMENT_DURATION 300  // 5 分钟

time_t segment_start_time = 0;
AVFormatContext *file_oc = NULL;

void check_segment_switch() {
    time_t now = time(NULL);
    
    if (!segment_start_time) {
        segment_start_time = now;
        return;
    }
    
    if (now - segment_start_time >= SEGMENT_DURATION) {
        // 关闭当前文件
        av_write_trailer(file_oc);
        avio_closep(&file_oc->pb);
        avformat_free_context(file_oc);
        
        // 创建新文件
        char filename[128];
        snprintf(filename, sizeof(filename), "video_%ld.mp4", now);
        init_file_output(&file_oc, filename);
        
        segment_start_time = now;
        printf("Segment switched: %s\n", filename);
    }
}
```

---

## 7. OSD 信息叠加

### 7.1 需求分析

**叠加内容**:
- 时间戳（年月日时分秒）
- 设备名称/编号
- GPS 坐标（可选）
- 温度/湿度（传感器数据）

### 7.2 技术方案

**方案一：libass 字幕库**
```bash
sudo apt-get install libass-dev
```

```c
#include <ass/ass.h>

ASS_Library *ass_lib;
ASS_Renderer *ass_renderer;
ASS_Track *track;

// 初始化
void osd_init() {
    ass_lib = ass_library_init();
    ass_renderer = ass_renderer_init(ass_lib);
    track = ass_new_track(ass_renderer);
    
    // 添加样式
    ass_add_event(track, "ScriptType: v4.00+", 0);
    ass_add_event(track, "PlayResX: 1920", 0);
    ass_add_event(track, "PlayResY: 1080", 0);
}

// 叠加时间戳
void osd_draw_timestamp(AVFrame *frame) {
    time_t now = time(NULL);
    char time_str[64];
    strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", localtime(&now));
    
    char event[256];
    snprintf(event, sizeof(event), 
             "Dialogue: 0,0:00:00.00,0:00:01.00,Default,,0,0,0,,{%s}",
             time_str);
    
    ass_add_event(track, event, 0);
    
    // 渲染到 frame
    ASS_Image *img = ass_render_frame(ass_renderer, track, 
                                       av_gettime(), NULL);
    blend_osd_to_frame(frame, img);
}
```

**方案二：FFmpeg drawtext 滤镜**
```c
// 使用 FFmpeg 滤镜
AVFilterGraph *filter_graph;
AVFilterContext *buffersrc_ctx, *buffersink_ctx;

const char *filter_descr = 
    "drawtext=text='%{pts\\:localtime}':fontsize=24:fontcolor=white:x=10:y=10";

// 初始化滤镜图
avfilter_graph_create_filter(&buffersrc_ctx, 
                              avfilter_get_by_name("buffer"),
                              "in", NULL, NULL, filter_graph);

avfilter_graph_create_filter(&buffersink_ctx,
                              avfilter_get_by_name("drawtext"),
                              "out", filter_descr, NULL, filter_graph);
```

---

## 8. 高像素拍照

### 8.1 需求分析

**4800w 像素拍照**:
- 分辨率：8000x6000
- 格式：JPEG
- 质量：95%+
- 存储：本地 SD 卡

### 8.2 技术方案

**TurboJPEG 库**:
```bash
sudo apt-get install libturbojpeg0-dev
```

```c
#include <turbojpeg.h>

tjhandle jpeg_compressor;

// 初始化
jpeg_compressor = tjInitCompress();

// YUV 转 JPEG
unsigned char *jpeg_buf = NULL;
unsigned long jpeg_size;

tjCompress2(jpeg_compressor,
            yuv_data,      // YUV 数据
            width,         // 8000
            pitch,         // 行字节数
            height,        // 6000
            TJPF_YUV420,   // 像素格式
            &jpeg_buf,     // 输出 JPEG 缓冲
            &jpeg_size,    // JPEG 大小
            TJSAMP_420,    // 色度抽样
            95,            // 质量 95%
            TJFLAG_FASTDCT);

// 保存到文件
FILE *fp = fopen("photo_48mp.jpg", "wb");
fwrite(jpeg_buf, 1, jpeg_size, fp);
fclose(fp);

tjFree(jpeg_buf);
```

---

## 9. 多格式音频录音

### 9.1 WAV 格式

**无损 PCM 编码**:
```c
// WAV 文件头
typedef struct {
    char riff[4];          // "RIFF"
    uint32_t file_size;    // 文件大小 -8
    char wave[4];          // "WAVE"
    char fmt[4];           // "fmt "
    uint32_t fmt_size;     // 16
    uint16_t audio_format; // 1=PCM
    uint16_t channels;     // 2
    uint32_t sample_rate;  // 48000
    uint32_t byte_rate;    // SampleRate*NumChannels*BitsPerSample/8
    uint16_t block_align;  // NumChannels*BitsPerSample/8
    uint16_t bits_per_sample; // 16
    char data[4];          // "data"
    uint32_t data_size;    // 数据大小
} WavHeader;

// 写入 WAV 文件
void write_wav(const char* filename, int16_t *pcm_data, 
               int samples, int sample_rate, int channels) {
    FILE *fp = fopen(filename, "wb");
    
    WavHeader header;
    memcpy(header.riff, "RIFF", 4);
    memcpy(header.wave, "WAVE", 4);
    memcpy(header.fmt, "fmt ", 4);
    header.fmt_size = 16;
    header.audio_format = 1;
    header.channels = channels;
    header.sample_rate = sample_rate;
    header.bits_per_sample = 16;
    header.byte_rate = sample_rate * channels * 2;
    header.block_align = channels * 2;
    header.data_size = samples * 2;
    header.file_size = 36 + header.data_size;
    memcpy(header.data, "data", 4);
    
    fwrite(&header, 1, sizeof(header), fp);
    fwrite(pcm_data, 2, samples, fp);
    fclose(fp);
}
```

### 9.2 MP3 格式

**LAME 编码器**:
```bash
sudo apt-get install libmp3lame-dev
```

```c
#include <lame/lame.h>

lame_global_flags *gfp;

// 初始化
gfp = lame_init();
lame_set_in_samplerate(gfp, 48000);
lame_set_num_channels(gfp, 2);
lame_set_brate(gfp, 192);  // 192kbps
lame_init_params(gfp);

// 编码
int mp3_bytes = lame_encode_buffer_interleaved(gfp, 
                                                pcm_data, 
                                                samples,
                                                mp3_buf,
                                                mp3_buf_size);

// 写入文件
fwrite(mp3_buf, 1, mp3_bytes, fp);
```

---

## 10. 5G/WiFi联网

### 10.1 WiFi 连接

**NetworkManager DBus**:
```c
#include <nm-client.h>

NMClient *client;

// 扫描 WiFi
nm_client_wireless_get_access_points(client);

// 连接 WiFi
NMAccessPoint *ap = nm_client_get_access_point_by_path(client, "/org/freedesktop/NetworkManager/AccessPoint/1");

NMConnection *connection = nm_connection_new();
nm_connection_add_setting(connection, nm_setting_wireless_new());
nm_connection_add_setting(connection, nm_setting_wireless_security_new());

nm_client_activate_connection(client, connection, 
                               nm_access_point_get_device(ap),
                               NULL, NULL, NULL, NULL);
```

### 10.2 5G 模块

**Quectel EC20 拨号**:
```bash
# 使用 ModemManager
mmcli -m 0 --simple-connect="apn=5g.cn"

# 或使用 PPP 拨号
pppd call /etc/ppp/peers/quectel-ec20
```





1. 断线重连（Automatic Reconnection）
1.1 功能需求
网络波动或服务器异常时，推流中断后能自动重连，恢复推流。

重连过程中不丢失关键数据，恢复后保持音视频同步。

支持指数退避重试，避免频繁重连加重服务器负担。

1.2 实现原理
状态机管理：定义连接状态（CONNECTED, DISCONNECTED, RECONNECTING, RECOVERING）。

心跳检测：定期发送 RTMP ping 消息。

数据缓存：断网期间采集的音视频帧存入环形缓冲区，重连成功后优先发送。

重连策略：首次重连等待 1.5 秒，失败后逐次加倍（1.5s, 3s, 6s, 12s, 15s 上限）。

1.3 代码实现
新增结构体（可放在 encoder.h）：

typedef enum {
    NET_CONNECTED,
    NET_DISCONNECTED,
    NET_RECONNECTING,
    NET_RECOVERING
} NetState;

typedef struct {
    NetState state;
    int retry_count;
    int max_retry;
    int reconnect_delay_ms;          // 当前重连延迟
    int64_t last_heartbeat_time;     // 上次心跳时间
    int64_t last_data_time;          // 最后成功发送数据的时间
    RingBuffer *cache_buffer;        // 断网期间缓存的数据包
    pthread_mutex_t lock;
    pthread_cond_t cond;
} NetManager;
网络监控线程（独立线程）：

void *network_monitor_thread(void *arg) {
    NetManager *nm = (NetManager *)arg;
    while (g_running) {
        pthread_mutex_lock(&nm->lock);
        int64_t now = get_timestamp_ms();
        
        // 心跳超时检测（10 秒无数据认为断开）
        if (nm->state == NET_CONNECTED && now - nm->last_data_time > 10000) {
            nm->state = NET_DISCONNECTED;
            log_warning("Network timeout, entering reconnection mode");
        }
        
        // 重连逻辑
        if (nm->state == NET_DISCONNECTED || nm->state == NET_RECONNECTING) {
            if (nm->retry_count < nm->max_retry) {
                // 等待重连延迟
                struct timespec ts = get_timeout_ms(nm->reconnect_delay_ms);
                pthread_cond_timedwait(&nm->cond, &nm->lock, &ts);
                
                // 尝试重连
                if (reconnect_to_server() == 0) {
                    nm->state = NET_RECOVERING;
                    nm->retry_count = 0;
                    nm->reconnect_delay_ms = 1500;
                    log_info("Reconnected successfully, flushing cache...");
                    // 发送缓存数据
                    flush_cache_buffer(nm->cache_buffer);
                    nm->state = NET_CONNECTED;
                } else {
                    nm->retry_count++;
                    nm->reconnect_delay_ms = min(nm->reconnect_delay_ms * 2, 15000);
                    log_warning("Reconnect failed (%d), next retry in %d ms",
                                nm->retry_count, nm->reconnect_delay_ms);
                }
            } else {
                // 达到最大重试次数，停止推流
                log_error("Max retry reached, stopping stream");
                break;
            }
        }
        pthread_mutex_unlock(&nm->lock);
        sleep(1);  // 每秒检测一次
    }
    return NULL;
}
数据包缓存（在编码输出线程中）：

c
// 在 encoder_encode_video/audio 函数中，发送数据包前检查状态
if (nm->state != NET_CONNECTED) {
    // 将数据包存入缓存
    ring_buffer_push(nm->cache_buffer, pkt);
    return;  // 不发送
} else {
    // 正常发送
    int ret = av_interleaved_write_frame(oc, pkt);
    if (ret < 0) {
        // 发送失败，触发重连
        nm->state = NET_DISCONNECTED;
        ring_buffer_push(nm->cache_buffer, pkt);  // 缓存
    }
    nm->last_data_time = get_timestamp_ms();
}
缓存大小设计：根据网络恢复时间预期，缓存 10~30 秒的数据。使用环形缓冲区，新数据覆盖旧数据。

1.4 与现有架构集成
在 encoder.c 中初始化 NetManager，启动监控线程。

在 encoder_cleanup 中停止监控线程并释放缓存。怎么实现检测连接情况的？

---

**文档版本**: v1.0  
**最后更新**: 2026-03-14  
**用途**: 面试技术复盘与准备
