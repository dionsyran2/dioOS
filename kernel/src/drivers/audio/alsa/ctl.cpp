#include <drivers/audio/common.h>
#include <drivers/audio/alsa_ioctl.h>
#include <task_scheduler/task_scheduler.h>
#include <cstr.h>
#include <kerrno.h>
#include <kstdio.h>
#include <memory.h>

enum {
    MIXER_MASTER_VOL    = 1,
    MIXER_MASTER_SWITCH = 2,
    MIXER_OUTPUT_PATH   = 3,
};

static uint32_t mixer_count(snd_driver_t *drv) {
    return (drv->get_output_count() > 0) ? 3 : 2;
}

static bool mixer_fill_id(snd_driver_t *drv, uint32_t numid, snd_ctl_elem_id &id) {
    memset(&id, 0, sizeof(id));
    id.numid = numid;
    id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;

    switch (numid) {
        case MIXER_MASTER_VOL:    strcpy((char *)id.name, "Master Playback Volume"); return true;
        case MIXER_MASTER_SWITCH: strcpy((char *)id.name, "Master Playback Switch"); return true;
        case MIXER_OUTPUT_PATH:
            if (drv->get_output_count() <= 0) return false;
            strcpy((char *)id.name, "Output Path");
            return true;
        default: return false;
    }
}

static uint32_t mixer_resolve(snd_driver_t *drv, const snd_ctl_elem_id &id) {
    uint32_t total = mixer_count(drv);
    if (id.numid >= 1 && id.numid <= total) return id.numid;

    for (uint32_t i = 1; i <= total; i++) {
        snd_ctl_elem_id cand;
        if (mixer_fill_id(drv, i, cand) && strcmp((const char *)cand.name, (const char *)id.name) == 0) {
            return i;
        }
    }
    return 0;
}

int alsa_ctl_ioctl(void *ctx, uint64_t op, char *argp) {
    task_t *self = task_scheduler::get_current_task();
    auto *drv = (snd_driver_t *)ctx;
    if (!self || !drv) return -EFAULT;

    switch ((uint32_t)op) {
        case SNDRV_CTL_IOCTL_PVERSION: {
            int32_t ver = (2 << 16) | (0 << 8) | 15;
            return (self->write_to_userspace(argp, &ver, sizeof(ver)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_CTL_IOCTL_CARD_INFO: {
            snd_ctl_card_info info = drv->get_info();
            return (self->write_to_userspace(argp, &info, sizeof(info)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_CTL_IOCTL_PCM_NEXT_DEVICE: {
            int32_t req = -1;
            if (self->read_from_userspace(&req, argp, sizeof(req)) < 0) return -EFAULT;
            int32_t next = (req < 0) ? 0 : -1;
            return (self->write_to_userspace(argp, &next, sizeof(next)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_CTL_IOCTL_PCM_INFO: {
            snd_pcm_info info;
            if (self->read_from_userspace(&info, argp, sizeof(info)) < 0) return -EFAULT;
            drv->fill_pcm_info(info);
            return (self->write_to_userspace(argp, &info, sizeof(info)) < 0) ? -EFAULT : 0;
        }
        case SNDRV_CTL_IOCTL_PCM_PREFER_SUBDEVICE:
            return 0;

        case SNDRV_CTL_IOCTL_ELEM_LIST: {
            snd_ctl_elem_list list;
            if (self->read_from_userspace(&list, argp, sizeof(list)) < 0) return -EFAULT;

            uint32_t total = mixer_count(drv);
            list.count = total;
            list.used  = 0;

            if (list.space > 0 && list.pids && list.offset < total) {
                uint32_t n = total - list.offset;
                if (n > list.space) n = list.space;
                for (uint32_t i = 0; i < n; i++) {
                    snd_ctl_elem_id id;
                    mixer_fill_id(drv, list.offset + i + 1, id);
                    if (self->write_to_userspace((char *)(list.pids + i), &id, sizeof(id)) < 0) return -EFAULT;
                    list.used++;
                }
            }
            return (self->write_to_userspace(argp, &list, sizeof(list)) < 0) ? -EFAULT : 0;
        }

        case SNDRV_CTL_IOCTL_ELEM_INFO: {
            snd_ctl_elem_info info;
            if (self->read_from_userspace(&info, argp, sizeof(info)) < 0) return -EFAULT;

            uint32_t numid = mixer_resolve(drv, info.id);
            if (!numid) return -ENOENT;

            uint32_t item = info.value.enumerated.item;
            memset(&info, 0, sizeof(info));
            mixer_fill_id(drv, numid, info.id);
            info.access = SNDRV_CTL_ELEM_ACCESS_READ | SNDRV_CTL_ELEM_ACCESS_WRITE;

            if (numid == MIXER_MASTER_VOL) {
                info.type = SNDRV_CTL_ELEM_TYPE_INTEGER;
                info.count = 2;
                info.value.integer = { 0, 100, 1 };
            } else if (numid == MIXER_MASTER_SWITCH) {
                info.type = SNDRV_CTL_ELEM_TYPE_BOOLEAN;
                info.count = 1;
                info.value.integer = { 0, 1, 1 };
            } else {
                int cnt = drv->get_output_count();
                if (cnt <= 0) return -ENOENT;
                if (item >= (uint32_t)cnt) item = (uint32_t)(cnt - 1);
                info.type = SNDRV_CTL_ELEM_TYPE_ENUMERATED;
                info.count = 1;
                info.value.enumerated.items = (uint32_t)cnt;
                info.value.enumerated.item  = item;
                const char *name = drv->get_output_name((int)item);
                stringf(info.value.enumerated.name, sizeof(info.value.enumerated.name), "%s", name ? name : "Unknown");
            }
            return (self->write_to_userspace(argp, &info, sizeof(info)) < 0) ? -EFAULT : 0;
        }

        case SNDRV_CTL_IOCTL_ELEM_READ: {
            snd_ctl_elem_value val;
            if (self->read_from_userspace(&val, argp, sizeof(val)) < 0) return -EFAULT;
            uint32_t numid = mixer_resolve(drv, val.id);
            if (!numid) return -ENOENT;
            mixer_fill_id(drv, numid, val.id);

            if (numid == MIXER_MASTER_VOL) {
                uint8_t l = 100, r = 100;
                drv->get_master_volume(l, r);
                val.value.integer.value[0] = l;
                val.value.integer.value[1] = r;
            } else if (numid == MIXER_MASTER_SWITCH) {
                val.value.integer.value[0] = drv->get_master_mute() ? 0 : 1;
            } else {
                int active = drv->get_active_output();
                val.value.enumerated.item[0] = (active >= 0) ? (uint32_t)active : 0;
            }
            return (self->write_to_userspace(argp, &val, sizeof(val)) < 0) ? -EFAULT : 0;
        }

        case SNDRV_CTL_IOCTL_ELEM_WRITE: {
            snd_ctl_elem_value val;
            if (self->read_from_userspace(&val, argp, sizeof(val)) < 0) return -EFAULT;
            uint32_t numid = mixer_resolve(drv, val.id);
            if (!numid) return -ENOENT;

            if (numid == MIXER_MASTER_VOL) {
                long l = val.value.integer.value[0];
                long r = val.value.integer.value[1];
                l = (l < 0) ? 0 : (l > 100) ? 100 : l;
                r = (r < 0) ? 0 : (r > 100) ? 100 : r;
                drv->set_master_volume((uint8_t)l, (uint8_t)r);
            } else if (numid == MIXER_MASTER_SWITCH) {
                drv->set_master_mute(val.value.integer.value[0] == 0);
            } else {
                int idx = (int)val.value.enumerated.item[0];
                if (idx < 0 || idx >= drv->get_output_count()) return -EINVAL;
                if (!drv->set_active_output(idx)) return -EIO;
            }
            return (self->write_to_userspace(argp, &val, sizeof(val)) < 0) ? -EFAULT : 0;
        }

        case SNDRV_CTL_IOCTL_SUBSCRIBE_EVENTS: {
            int32_t sub = 0;
            return (self->write_to_userspace(argp, &sub, sizeof(sub)) < 0) ? -EFAULT : 0;
        }
    }

    serialf2("[ALSA CTL] IOCTL: 0x%llx\n", op);
    return -ENOTTY;
}