
#include "capture_video.h"
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
#include <poll.h>

static int video_fd = -1; // 鎽勫儚澶磋�惧�囨枃浠舵弿杩�?��
static struct buffer
{ // V4L2 mmap 缂撳啿淇℃伅
    void *start;
    size_t length;
} *buffers = NULL;
static unsigned int n_buffers = 0; // 缂撳啿鍖烘暟閲�

static pthread_t video_thread;         // 閲囬泦绾跨▼ ID
static VideoQueue *video_queue = NULL; // 鎸囧悜澶�?儴闃熷垪鐨勬寚閽�?

// YUYV 杞� YUV420P 绠€鍖栫増鏈�锛屾湭浼樺寲浣嗗彲�?�?
static void yuyv_to_yuv420p(const uint8_t *in, uint8_t *out, int width, int height)
{
    int y_size = width * height;
    uint8_t *y = out;
    uint8_t *u = out + y_size;
    uint8_t *v = out + y_size + y_size / 4;

    for (int i = 0; i < height; i += 2)
    {
        for (int j = 0; j < width; j += 2)
        {
            // YUYV 鎺掑�?锛歒0 U Y1 V
            int index = i * width * 2 + j * 2;
            // 鍥涗�? Y 鍒嗛�?
            y[i * width + j] = in[index];
            y[i * width + j + 1] = in[index + 2];
            y[(i + 1) * width + j] = in[index + width * 2];
            y[(i + 1) * width + j + 1] = in[index + width * 2 + 2];
            // U 鍒嗛噺锛�?彇涓婅��? Y 鍚庣�? U
            u[(i / 2) * (width / 2) + j / 2] = in[index + 1];
            // V 鍒嗛噺锛�?彇涓婅��? Y 鍚庣�? V
            v[(i / 2) * (width / 2) + j / 2] = in[index + 3];
        }
    }
}

// 瑙嗛�戦噰闆嗙嚎绋�??嚱鏁�?
static void *video_thread_func(void *arg)
{
    struct pollfd fds;
    fds.fd = video_fd;
    fds.events = POLLIN;

    int64_t pts = 0; // �?у�?鍙凤紝鐢ㄤ綔 PTS
    while (g_running)
    {
        // 浣跨�? poll 绛�?�緟鏁版嵁锛岃秴鏃� 1000ms 浠ヤ究妫�?鏌ラ�?�?鍑烘爣蹇�?
        if (poll(&fds, 1, 1000) <= 0)
            continue;

        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        if (ioctl(video_fd, VIDIOC_DQBUF, &buf) == -1)
        {
            perror("VIDIOC_DQBUF");
            break;
        }

        // 鍒涘缓瑙嗛�戝抚缁撴�?
        VideoFrame *frame = malloc(sizeof(VideoFrame));
        frame->size = VIDEO_WIDTH * VIDEO_HEIGHT * 3 / 2; // YUV420P 澶у皬
        frame->data = malloc(frame->size);
        frame->pts = pts++;

        // 灏嗛噰闆嗙殑 YUYV 鏍煎紡杞�鎹�涓�? YUV420P
        yuyv_to_yuv420p(buffers[buf.index].start, frame->data, VIDEO_WIDTH, VIDEO_HEIGHT);

        // 灏嗗抚鏀惧叆闃熷�?锛堝�傛灉闃熷垪婊′細闃�?��烇級
        video_queue_push(video_queue, frame);

        // 灏嗙紦鍐插尯閲嶆柊鍔犲叆闃熷�?锛屼緵鎽�?儚澶寸户缁�浣跨�?
        if (ioctl(video_fd, VIDIOC_QBUF, &buf) == -1)
        {
            perror("VIDIOC_QBUF");
            break;
        }
    }
    return NULL;
}

// 鍒濆��??寲鎽�?儚澶�?
int video_capture_init(const char *device)
{
    video_fd = open(device, O_RDWR);
    if (video_fd < 0)
    {
        perror("open video device");
        return -1;
    }

    // 璁剧疆瑙嗛�戞牸�?�?
    struct v4l2_format fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = VIDEO_WIDTH;
    fmt.fmt.pix.height = VIDEO_HEIGHT;
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV; // 鎽勫儚澶磋緭鍑� YUYV 鏍煎�?
    fmt.fmt.pix.field = V4L2_FIELD_INTERLACED;
    if (ioctl(video_fd, VIDIOC_S_FMT, &fmt) < 0)
    {
        perror("VIDIOC_S_FMT");
        close(video_fd);
        return -1;
    }

    // 鐢宠��?�紦鍐插�?
    struct v4l2_requestbuffers req;
    memset(&req, 0, sizeof(req));
    req.count = 4; // 鐢宠�� 4 涓�缂撳啿鍖�?
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (ioctl(video_fd, VIDIOC_REQBUFS, &req) < 0)
    {
        perror("VIDIOC_REQBUFS");
        close(video_fd);
        return -1;
    }

    buffers = calloc(req.count, sizeof(*buffers));
    n_buffers = req.count;

    // 鏌ヨ�㈠苟鏄犲皠姣忎釜缂撳啿鍖�
    for (unsigned int i = 0; i < req.count; i++)
    {
        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (ioctl(video_fd, VIDIOC_QUERYBUF, &buf) < 0)
        {
            perror("VIDIOC_QUERYBUF");
            goto err;
        }
        buffers[i].length = buf.length;
        buffers[i].start = mmap(NULL, buf.length, PROT_READ | PROT_WRITE,
                                MAP_SHARED, video_fd, buf.m.offset);
        if (buffers[i].start == MAP_FAILED)
        {
            perror("mmap");
            goto err;
        }
    }

    // 灏嗘墍鏈夌紦鍐插�?鏀惧叆闃熷�?
    for (unsigned int i = 0; i < req.count; i++)
    {
        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (ioctl(video_fd, VIDIOC_QBUF, &buf) < 0)
        {
            perror("VIDIOC_QBUF");
            goto err;
        }
    }

    // 鍚�鍔ㄨ�嗛�戞�?
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(video_fd, VIDIOC_STREAMON, &type) < 0)
    {
        perror("VIDIOC_STREAMON");
        goto err;
    }

    return 0;

err:
    // 閲婃斁�?�插垎閰嶇殑璧勬�?
    for (unsigned int i = 0; i < n_buffers; i++)
        if (buffers[i].start)
            munmap(buffers[i].start, buffers[i].length);
    free(buffers);
    close(video_fd);
    return -1;
}

int video_capture_start(VideoQueue *queue)
{
    video_queue = queue;
    return pthread_create(&video_thread, NULL, video_thread_func, NULL);
}

void video_capture_stop(void)
{
    pthread_join(video_thread, NULL);
    // 鍋滄�㈡�?
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    ioctl(video_fd, VIDIOC_STREAMOFF, &type);
    // 閲婃�? mmap
    for (unsigned int i = 0; i < n_buffers; i++)
        munmap(buffers[i].start, buffers[i].length);
    free(buffers);
    close(video_fd);
}
