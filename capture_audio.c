#include "capture_audio.h"
#include <poll.h>

static snd_pcm_t *pcm_handle = NULL;   // ALSA PCM 鍙ユ焺
static pthread_t audio_thread;         // 閲囬泦绾跨▼ ID
static AudioQueue *audio_queue = NULL; // 鎸囧悜澶栭儴闃熷垪

// 闊抽�戦噰闆嗙嚎绋嬪嚱鏁�
static void *audio_thread_func(void *arg)
{
    int frame_bytes = snd_pcm_format_width(SND_PCM_FORMAT_S16_LE) / 8 * AUDIO_CHANNELS; // 姣忓抚瀛楄妭鏁帮紙2 瀛楄妭锛�
    char *pcm_buffer = malloc(AUDIO_FRAME_SAMPLES * frame_bytes);
    if (!pcm_buffer)
    {
        perror("malloc audio buffer");
        return NULL;
    }

    // 鑾峰彇 PCM 璁惧�囩殑 poll 鎻忚堪绗︽暟閲�
    int pollfd_count = snd_pcm_poll_descriptors_count(pcm_handle);
    struct pollfd *pfds = malloc(sizeof(struct pollfd) * pollfd_count);
    if (!pfds) {
        perror("malloc pollfds");
        free(pcm_buffer);
        return NULL;
    }
    snd_pcm_poll_descriptors(pcm_handle, pfds, pollfd_count);

    int64_t pts = 0; // 鍒濆�嬮噰鏍风偣浣滀负 PTS
    while (g_running)
    {
        // poll 绛夊緟鏁版嵁锛岃秴鏃� 1000ms
        int ret = poll(pfds, pollfd_count, 1000);
        if (ret < 0) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }
        if (ret == 0) continue; // 瓒呮椂锛岄噸鏂版�€鏌� g_running

        // 妫€鏌ュ摢浜涙弿杩扮�﹀氨缁�
        unsigned short revents;
        for (int i = 0; i < pollfd_count; i++) {
            snd_pcm_poll_descriptors_revents(pcm_handle, pfds + i, 1, &revents);
            if (revents & POLLIN) {
                // 鍙�璇诲彇鏁版嵁
                snd_pcm_sframes_t frames = snd_pcm_readi(pcm_handle, pcm_buffer, AUDIO_FRAME_SAMPLES);
                if (frames < 0)
                {
                    if (frames == -EPIPE)
                    {
                        // 缂撳啿鍖烘孩鍑猴紝灏濊瘯鎭㈠��
                        fprintf(stderr, "Audio overrun, recovering...\n");
                        snd_pcm_prepare(pcm_handle);
                        continue;
                    } else {
                        // 鍏朵粬閿欒��閫€鍑哄惊鐜�
                        fprintf(stderr, "snd_pcm_readi error: %s\n", snd_strerror(frames));
                        goto exit;
                    }
                }

                // 鍒涘缓闊抽�戝抚缁撴瀯
                AudioFrame *frame = malloc(sizeof(AudioFrame));
                frame->nb_samples = frames;
                frame->size = frames * frame_bytes;
                frame->data = malloc(frame->size);
                memcpy(frame->data, pcm_buffer, frame->size);
                frame->pts = pts;
                pts += frames; // 鏇存柊 PTS

                // 鏀惧叆闃熷垪
                audio_queue_push(audio_queue, frame);
            }
        }
    }

exit:
    free(pfds);
    free(pcm_buffer);
    return NULL;
}

int audio_capture_init(const char *device)
{
    int err;
    snd_pcm_hw_params_t *hw_params;
    unsigned int rate = AUDIO_SAMPLE_RATE;
    int dir;
    snd_pcm_uframes_t period_size = AUDIO_FRAME_SAMPLES;

    // 鎵撳紑 PCM 璁惧�囷紝鍙�璇绘ā寮�
    if ((err = snd_pcm_open(&pcm_handle, device, SND_PCM_STREAM_CAPTURE, 0)) < 0)
    {
        fprintf(stderr, "cannot open audio device %s (%s)\n", device, snd_strerror(err));
        return -1;
    }

    // 鍒嗛厤纭�浠跺弬鏁扮粨鏋�
    snd_pcm_hw_params_malloc(&hw_params);
    snd_pcm_hw_params_any(pcm_handle, hw_params);

    // 璁剧疆纭�浠跺弬鏁�
    snd_pcm_hw_params_set_access(pcm_handle, hw_params, SND_PCM_ACCESS_RW_INTERLEAVED); // 浜ら敊妯″紡
    snd_pcm_hw_params_set_format(pcm_handle, hw_params, SND_PCM_FORMAT_S16_LE);         // 16浣嶅皬绔�
    snd_pcm_hw_params_set_channels(pcm_handle, hw_params, AUDIO_CHANNELS);              // 澹伴亾鏁�
    snd_pcm_hw_params_set_rate_near(pcm_handle, hw_params, &rate, &dir);                // 閲囨牱鐜�
    snd_pcm_hw_params_set_period_size_near(pcm_handle, hw_params, &period_size, &dir);  // 鍛ㄦ湡澶у皬

    // 搴旂敤纭�浠跺弬鏁�
    if ((err = snd_pcm_hw_params(pcm_handle, hw_params)) < 0)
    {
        fprintf(stderr, "cannot set parameters (%s)\n", snd_strerror(err));
        snd_pcm_close(pcm_handle);
        return -1;
    }

    snd_pcm_hw_params_free(hw_params);
    snd_pcm_prepare(pcm_handle); // 鍑嗗�� PCM 璁惧��

    printf("Audio initialized: rate=%u, channels=%u, period=%lu\n", rate, AUDIO_CHANNELS, period_size);
    return 0;
}

int audio_capture_start(AudioQueue *queue)
{
    audio_queue = queue;
    return pthread_create(&audio_thread, NULL, audio_thread_func, NULL);
}

void audio_capture_stop(void)
{
    // 鍋滄�� PCM 閲囬泦锛屼娇寰� snd_pcm_readi 杩斿洖閿欒��
    snd_pcm_drop(pcm_handle);
    pthread_join(audio_thread, NULL);
    snd_pcm_close(pcm_handle);
}
