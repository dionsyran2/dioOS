#include <drivers/audio/common.h>
#include <drivers/audio/alsa_ioctl.h>
#include <drivers/filesystems/devfs/devfs.h>
#include <drivers/timers/common.h>
#include <task_scheduler/task_scheduler.h>
#include <cstr.h>
#include <kerrno.h>
#include <kstdio.h>
#include <memory.h>

extern int alsa_ctl_ioctl(void *ctx, uint64_t op, char *argp);
extern int alsa_hw_refine(const snd_pcm_hardware &hw, snd_pcm_hw_params *p);
extern int alsa_hw_params(alsa_pcm_node_t *pcm, const snd_pcm_hardware &hw, snd_pcm_hw_params *p);

static void update_hw_ptr(alsa_pcm_node_t *pcm) {
    if (!pcm->params.frame_bytes || !pcm->boundary) return;
    uint64_t buffered = pcm->driver->pcm_buffered_bytes(pcm->device) / pcm->params.frame_bytes;
    if (buffered > pcm->buffer_frames) buffered = pcm->buffer_frames;
    pcm->hw_ptr = (pcm->appl_ptr + pcm->boundary - buffered) % pcm->boundary;
}

void alsa_pcm_node_t::wake_poll_list(int event) {
    polling_list.lock();
    for (int i = 0; i < polling_list.size();) {
        poll_table_t *pt = polling_list.get(i);
        if (pt->events & event) {
            pt->callback(pt);
            polling_list.remove_at(i);
            continue;
        }
        i++;
    }
    polling_list.unlock();
}

static void alsa_pcm_on_event(void *ctx) {
    auto *pcm = (alsa_pcm_node_t *)ctx;
    if (pcm) pcm->wake_poll_list(POLLOUT);
}

static int alsa_pcm_poll(void *context, int events, poll_table_t *pt) {
    auto *pcm = (alsa_pcm_node_t *)context;
    if (!pcm || !pcm->driver) return POLLERR;

    if (pt) {
        pt->poll_list.lock();
        pcm->polling_list.lock();
        bool found = false;
        for (int i = 0; i < pcm->polling_list.size(); i++) {
            if (pcm->polling_list.get(i) == pt) { found = true; break; }
        }
        if (!found) {
            pcm->polling_list.add(pt);
            pt->poll_list.add(&pcm->polling_list);
        }
        pcm->polling_list.unlock();
        pt->poll_list.unlock();
    }

    if (pcm->state == SNDRV_PCM_STATE_RUNNING && pcm->driver->pcm_take_xrun(pcm->device)) {
        pcm->state = SNDRV_PCM_STATE_XRUN;
    }

    if (pcm->state == SNDRV_PCM_STATE_XRUN) return ((events & POLLOUT) ? POLLOUT : 0) | POLLERR;
    if (pcm->state == SNDRV_PCM_STATE_OPEN || pcm->state == SNDRV_PCM_STATE_SETUP) return POLLERR;

    int ret = 0;
    if ((events & POLLOUT) && pcm->params.frame_bytes) {
        uint64_t buffered = pcm->driver->pcm_buffered_bytes(pcm->device) / pcm->params.frame_bytes;
        uint64_t avail = (buffered < pcm->buffer_frames) ? (pcm->buffer_frames - buffered) : 0;
        if (avail >= pcm->avail_min) ret |= POLLOUT;
    }
    return ret;
}

static int alsa_pcm_ioctl(void *ctx, uint64_t op, char *argp) {
    task_t *self = task_scheduler::get_current_task();
    auto *pcm = (alsa_pcm_node_t *)ctx;
    if (!self || !pcm || !pcm->driver) return -EFAULT;

    switch ((uint32_t)op) {
        case SNDRV_PCM_IOCTL_PVERSION: {
            int32_t ver = (2 << 16) | (0 << 8) | 17;
            return (self->write_to_userspace(argp, &ver, sizeof(ver)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_PCM_IOCTL_USER_PVERSION:
        case SNDRV_PCM_IOCTL_TSTAMP:
        case SNDRV_PCM_IOCTL_TTSTAMP:
        case SNDRV_PCM_IOCTL_HWSYNC:
            return 0;

        case SNDRV_PCM_IOCTL_INFO: {
            snd_pcm_info info;
            memset(&info, 0, sizeof(info));
            info.stream = pcm->stream;
            info.device = pcm->device;
            pcm->driver->fill_pcm_info(info);
            return (self->write_to_userspace(argp, &info, sizeof(info)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_PCM_IOCTL_HW_REFINE: {
            snd_pcm_hardware hw;
            if (!pcm->driver->get_pcm_hardware(pcm->device, pcm->stream, hw)) return -ENODEV;
            snd_pcm_hw_params p;
            if (self->read_from_userspace(&p, argp, sizeof(p)) < 0) return -EFAULT;
            int r = alsa_hw_refine(hw, &p);
            if (r < 0) {
                serialf2("[ALSA PCM] HW_REFINE failed: %d\n", r);
                return r;
            }
            return (self->write_to_userspace(argp, &p, sizeof(p)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_PCM_IOCTL_HW_PARAMS: {
            snd_pcm_hardware hw;
            if (!pcm->driver->get_pcm_hardware(pcm->device, pcm->stream, hw)) return -ENODEV;
            snd_pcm_hw_params p;
            if (self->read_from_userspace(&p, argp, sizeof(p)) < 0) return -EFAULT;
            int r = alsa_hw_params(pcm, hw, &p);
            if (r < 0) {
                serialf2("[ALSA PCM] HW_PARAMS failed: %d\n", r);
                return r;
            }
            return (self->write_to_userspace(argp, &p, sizeof(p)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_PCM_IOCTL_HW_FREE:
            pcm->driver->pcm_stop(pcm->device, pcm->stream);
            pcm->state = SNDRV_PCM_STATE_OPEN;
            return 0;

        case SNDRV_PCM_IOCTL_SW_PARAMS: {
            snd_pcm_sw_params sw;
            if (self->read_from_userspace(&sw, argp, sizeof(sw)) < 0) return -EFAULT;

            pcm->avail_min       = sw.avail_min ? sw.avail_min : pcm->period_frames;
            pcm->start_threshold = sw.start_threshold ? sw.start_threshold : pcm->period_frames;
            pcm->stop_threshold  = sw.stop_threshold ? sw.stop_threshold : pcm->buffer_frames;

            // Clamp start_threshold below the 1024-byte DMA guard band so prefill can trigger start()
            if (pcm->params.frame_bytes) {
                uint64_t guard_frames = (pcm->buffer_frames >= pcm->period_frames * 3)
                          ? pcm->period_frames
                          : ((1024 + pcm->params.frame_bytes - 1) / pcm->params.frame_bytes);
                uint64_t max_start = (pcm->buffer_frames > guard_frames)
                                ? (pcm->buffer_frames - guard_frames) : pcm->period_frames;
                if (pcm->start_threshold > max_start) pcm->start_threshold = max_start;
            }

            sw.boundary = pcm->boundary;
            return (self->write_to_userspace(argp, &sw, sizeof(sw)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_PCM_IOCTL_SYNC_PTR: {
            snd_pcm_sync_ptr sp;
            if (self->read_from_userspace(&sp, argp, sizeof(sp)) < 0) return -EFAULT;
            if (!(sp.flags & SNDRV_PCM_SYNC_PTR_APPL))      pcm->appl_ptr  = sp.c.control.appl_ptr;
            if (!(sp.flags & SNDRV_PCM_SYNC_PTR_AVAIL_MIN)) pcm->avail_min = sp.c.control.avail_min;

            if (pcm->state == SNDRV_PCM_STATE_RUNNING && pcm->driver->pcm_take_xrun(pcm->device)) {
                pcm->state = SNDRV_PCM_STATE_XRUN;
            }

            update_hw_ptr(pcm);
            sp.s.status.state      = pcm->state;
            sp.s.status.hw_ptr     = pcm->hw_ptr;
            sp.c.control.appl_ptr  = pcm->appl_ptr;
            sp.c.control.avail_min = pcm->avail_min;
            return (self->write_to_userspace(argp, &sp, sizeof(sp)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_PCM_IOCTL_PREPARE:
        case SNDRV_PCM_IOCTL_RESET:
            pcm->driver->pcm_prepare(pcm->device, pcm->stream);
            pcm->appl_ptr = 0;
            pcm->hw_ptr   = 0;
            pcm->state    = SNDRV_PCM_STATE_PREPARED;
            return 0;

        case SNDRV_PCM_IOCTL_START:
            pcm->driver->pcm_start(pcm->device, pcm->stream);
            pcm->state = SNDRV_PCM_STATE_RUNNING;
            return 0;

        case SNDRV_PCM_IOCTL_DROP:
            pcm->driver->pcm_stop(pcm->device, pcm->stream);
            pcm->state = SNDRV_PCM_STATE_SETUP;
            return 0;

        case SNDRV_PCM_IOCTL_DRAIN:
            if (pcm->state == SNDRV_PCM_STATE_PREPARED && pcm->driver->pcm_buffered_bytes(pcm->device) > 0) {
                pcm->driver->pcm_start(pcm->device, pcm->stream);
                pcm->state = SNDRV_PCM_STATE_RUNNING;
            }
            if (pcm->state == SNDRV_PCM_STATE_RUNNING) {
                pcm->state = SNDRV_PCM_STATE_DRAINING;
                while (pcm->driver->pcm_buffered_bytes(pcm->device) > 0) Sleep(5);
                pcm->driver->pcm_stop(pcm->device, pcm->stream);
            }
            pcm->state = SNDRV_PCM_STATE_SETUP;
            return 0;

        case SNDRV_PCM_IOCTL_DELAY: {
            snd_pcm_sframes_t frames = pcm->params.frame_bytes
                ? (snd_pcm_sframes_t)(pcm->driver->pcm_buffered_bytes(pcm->device) / pcm->params.frame_bytes)
                : 0;
            return (self->write_to_userspace(argp, &frames, sizeof(frames)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_PCM_IOCTL_WRITEI_FRAMES: {
            if (pcm->driver->pcm_take_xrun(pcm->device)) {
                pcm->state = SNDRV_PCM_STATE_XRUN;
                return -EPIPE;
            }
            if (pcm->state == SNDRV_PCM_STATE_XRUN) return -EPIPE;
            if (!pcm->params.frame_bytes) return -EBADFD;

            snd_xferi xfer;
            if (self->read_from_userspace(&xfer, argp, sizeof(xfer)) < 0) return -EFAULT;

            uint8_t bounce[4096];
            uint64_t total_bytes = xfer.frames * pcm->params.frame_bytes;
            uint64_t written = 0;
            auto *src = (uint8_t *)xfer.buf;

            while (written < total_bytes) {
                uint32_t chunk = (total_bytes - written > sizeof(bounce))
                               ? sizeof(bounce) : (uint32_t)(total_bytes - written);
                chunk -= (chunk % pcm->params.frame_bytes);
                if (!chunk) break;

                if (self->read_from_userspace(bounce, src + written, chunk) < 0) return -EFAULT;
                int w = pcm->driver->pcm_write(pcm->device, bounce, chunk);
                if (w == 0 && pcm->state == SNDRV_PCM_STATE_PREPARED) {
                    pcm->driver->pcm_start(pcm->device, pcm->stream);
                    pcm->state = SNDRV_PCM_STATE_RUNNING;
                    continue;
                }
                if (w <= 0) break;
                written += (uint32_t)w;

                if (pcm->state == SNDRV_PCM_STATE_PREPARED) {
                    uint64_t buf_frames = pcm->driver->pcm_buffered_bytes(pcm->device) / pcm->params.frame_bytes;
                    if (buf_frames >= pcm->start_threshold) {
                        pcm->driver->pcm_start(pcm->device, pcm->stream);
                        pcm->state = SNDRV_PCM_STATE_RUNNING;
                    }
                }
            }

            uint64_t frames_written = written / pcm->params.frame_bytes;
            pcm->appl_ptr = (pcm->appl_ptr + frames_written) % pcm->boundary;
            update_hw_ptr(pcm);

            xfer.result = (snd_pcm_sframes_t)frames_written;
            return (self->write_to_userspace(argp, &xfer, sizeof(xfer)) < 0) ? -EFAULT : 0;
        }
    }

    serialf2("[ALSA PCM] IOCTL: 0x%llx\n", op);
    return -ENOTTY;
}

static devfs_ops_t control_ops  = { .ioctl = alsa_ctl_ioctl };
static devfs_ops_t playback_ops = { .ioctl = alsa_pcm_ioctl, .poll = alsa_pcm_poll };
static devfs_ops_t capture_ops  = {};
static devfs_ops_t timer_ops    = {};
static int next_card_id = 0;

namespace drivers::alsa {
    void install_device(snd_driver_t *driver) {
        vnode_t *snd = devfs::resolve_path("/snd");
        if (!snd) {
            devfs::mknod("/snd", 0777 | S_IFDIR, nullptr, nullptr);
            snd = devfs::resolve_path("/snd");
            if (!snd) return;
        }
        snd->close();

        vnode_t *timer = devfs::resolve_path("/snd/timer");
        if (!timer) devfs::mknod("/snd/timer", 0777 | S_IFCHR, &timer_ops, nullptr);
        else timer->close();

        int id = __atomic_fetch_add(&next_card_id, 1, __ATOMIC_ACQ_REL);
        driver->card_index = id;

        char path[256];
        stringf(path, sizeof(path), "/snd/controlC%d", id);
        devfs::mknod(path, 0777 | S_IFCHR, &control_ops, driver);

        auto *play = new alsa_pcm_node_t{ driver, 0, 0, SNDRV_PCM_STATE_OPEN };
        driver->set_pcm_notify(alsa_pcm_on_event, play);
        stringf(path, sizeof(path), "/snd/pcmC%dD%dp", id, 0);
        devfs::mknod(path, 0777 | S_IFCHR, &playback_ops, play);

        auto *cap = new alsa_pcm_node_t{ driver, 0, 1, SNDRV_PCM_STATE_OPEN };
        stringf(path, sizeof(path), "/snd/pcmC%dD%dc", id, 0);
        devfs::mknod(path, 0777 | S_IFCHR, &capture_ops, cap);
    }
}