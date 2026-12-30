#pragma once
#include <stdint.h>
#include <drivers/audio/alsa_ioctl.h>
#include <task_scheduler/task_scheduler.h>
#include <dbits/poll.h>

#define SNDRV_PCM_FORMAT_S8      0
#define SNDRV_PCM_FORMAT_U8      1
#define SNDRV_PCM_FORMAT_S16_LE  2
#define SNDRV_PCM_FORMAT_S24_LE  6   // 24-bit in 32-bit container
#define SNDRV_PCM_FORMAT_S32_LE  10

#define SNDRV_PCM_FMTBIT_S8      (1ULL << SNDRV_PCM_FORMAT_S8)
#define SNDRV_PCM_FMTBIT_U8      (1ULL << SNDRV_PCM_FORMAT_U8)
#define SNDRV_PCM_FMTBIT_S16_LE  (1ULL << SNDRV_PCM_FORMAT_S16_LE)
#define SNDRV_PCM_FMTBIT_S24_LE  (1ULL << SNDRV_PCM_FORMAT_S24_LE)
#define SNDRV_PCM_FMTBIT_S32_LE  (1ULL << SNDRV_PCM_FORMAT_S32_LE)

// Standard ALSA rate bits
#define SNDRV_PCM_RATE_8000      (1U << 1)
#define SNDRV_PCM_RATE_11025     (1U << 2)
#define SNDRV_PCM_RATE_16000     (1U << 3)
#define SNDRV_PCM_RATE_22050     (1U << 4)
#define SNDRV_PCM_RATE_32000     (1U << 5)
#define SNDRV_PCM_RATE_44100     (1U << 6)
#define SNDRV_PCM_RATE_48000     (1U << 7)
#define SNDRV_PCM_RATE_64000     (1U << 8)
#define SNDRV_PCM_RATE_88200     (1U << 9)
#define SNDRV_PCM_RATE_96000     (1U << 10)
#define SNDRV_PCM_RATE_176400    (1U << 11)
#define SNDRV_PCM_RATE_192000    (1U << 12)

struct snd_pcm_hardware {
    uint32_t info;              // SNDRV_PCM_INFO_INTERLEAVED | BLOCK_TRANSFER
    uint64_t formats;           // Bitmask of SNDRV_PCM_FMTBIT_*
    uint32_t rates;             // Bitmask of SNDRV_PCM_RATE_*
    uint32_t rate_min;
    uint32_t rate_max;
    uint32_t channels_min;
    uint32_t channels_max;
    uint32_t buffer_bytes_max;
    uint32_t period_bytes_min;
    uint32_t period_bytes_max;
    uint32_t periods_min;
    uint32_t periods_max;
    uint32_t period_align;      // DMA alignment in bytes (e.g. 128 for HDA, 4 for AC'97)
};

struct snd_pcm_runtime_params {
    uint32_t format;
    uint32_t rate;
    uint32_t channels;
    uint32_t frame_bytes;
    uint32_t periods;
    uint32_t period_bytes;
    uint32_t buffer_bytes;
};

class snd_driver_t {
public:
    int card_index = 0;

    virtual snd_ctl_card_info get_info() = 0;
    virtual void fill_pcm_info(snd_pcm_info &pcm_info) = 0;
    virtual bool get_pcm_hardware(int device, int stream, snd_pcm_hardware &hw) = 0;

    virtual int  pcm_hw_params(int device, int stream, const snd_pcm_runtime_params &params) = 0;
    virtual int  pcm_prepare(int device, int stream) = 0;
    virtual int  pcm_start(int device, int stream) = 0;
    virtual int  pcm_stop(int device, int stream) = 0;
    virtual int  pcm_write(int device, const uint8_t *data, uint32_t len) = 0;
    virtual uint32_t pcm_buffered_bytes(int device) = 0;

    virtual void        get_master_volume(uint8_t &left, uint8_t &right) { left = 100; right = 100; }
    virtual void        set_master_volume(uint8_t left, uint8_t right) {}
    virtual bool        get_master_mute() { return false; }
    virtual void        set_master_mute(bool mute) {}

    virtual int         get_output_count() { return 0; }
    virtual const char *get_output_name(int index) { return nullptr; }
    virtual int         get_active_output() { return -1; }
    virtual bool        set_active_output(int index) { return false; }

    virtual bool pcm_take_xrun(int device) { return false; }

    void (*pcm_notify_cb)(void *ctx) = nullptr;
    void *pcm_notify_ctx = nullptr;

    void set_pcm_notify(void (*cb)(void *), void *ctx) {
        this->pcm_notify_ctx = ctx;
        this->pcm_notify_cb  = cb;
    }

    void notify_pcm_event() {
        if (this->pcm_notify_cb) this->pcm_notify_cb(this->pcm_notify_ctx);
    }
};

struct alsa_pcm_node_t {
    snd_driver_t           *driver = nullptr;
    int                     device = 0;
    int                     stream = 0; // 0 = playback, 1 = capture
    int32_t                 state  = 0;
    snd_pcm_runtime_params  params = {};
    uint64_t                buffer_frames   = 0;
    uint64_t                period_frames   = 0;
    uint64_t                start_threshold = 0;
    uint64_t                stop_threshold  = 0;
    uint64_t                avail_min       = 0;
    uint64_t                boundary        = 0;
    uint64_t                appl_ptr        = 0;
    uint64_t                hw_ptr          = 0;

    kstd::linked_list_t<poll_table_t *> polling_list;
    void wake_poll_list(int event);
};

namespace drivers {
    namespace alsa {
        void install_device(snd_driver_t *driver);
    }
}