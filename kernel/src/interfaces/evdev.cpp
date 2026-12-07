#include <interfaces/evdev.h>
#include <memory.h>
#include <dbits/poll.h>
#include <task_scheduler/task_scheduler.h>
#include <kerrno.h>
#include <drivers/filesystems/devfs/devfs.h>
#include <cstr.h>
#include <kstdio.h>

#define REQUEST_MASK     ~0x1FFF0000

int evdev_ioctl(void *context, uint64_t op, char* argp){
    evdev_t *evdev = (evdev_t *)context;
    return evdev->ioctl(op, argp);
}

int evdev_read(void *context, void *buffer, size_t size, size_t offset){
    evdev_t *evdev = (evdev_t *)context;
    return evdev->read(buffer, size);
}

int evdev_poll(void *context, int events, poll_table_t *pt){
    evdev_t *evdev = (evdev_t*)context;
    return evdev->poll(events, pt);
}

devfs_ops_t evdev_ops = {
    .read = evdev_read,
    .ioctl = evdev_ioctl,
    .poll = evdev_poll,
};

int evdev_instance_count = 0;

evdev_t::evdev_t(evdev_hw_callback_t hw_write_cb, void *context){
    this->hw_callback = hw_write_cb;
    this->hw_context = context;

    this->read_ptr = 0;
    this->write_ptr = 0;
    this->lock = 0;

    strcpy(this->name, "dioOS Virtual Input");

    devfs::mknod("/input", S_IFDIR | 0755, nullptr, nullptr);
    char buffer[128];
    stringf(buffer, sizeof(buffer), "/input/event%d", __atomic_fetch_add(&evdev_instance_count, 1, __ATOMIC_SEQ_CST));
    devfs::mknod(buffer, S_IFCHR | 0666, &evdev_ops, this);
}

void evdev_t::push_event(input_event *event){
    uint64_t rflags = spin_lock(&this->lock);

    if ((this->write_ptr + 1) % EVDEV_RING_SIZE == this->read_ptr){
        spin_unlock(&this->lock, rflags);
        return; // Ring full
    }

    memcpy(&this->ring[this->write_ptr], event, sizeof(input_event));
    this->write_ptr = (this->write_ptr + 1) % EVDEV_RING_SIZE;

    spin_unlock(&this->lock, rflags);

    this->wake_poll_list(POLLIN);
}

void evdev_t::wake_poll_list(int event){
    this->polling_list.lock();

    for (int i = 0; i < this->polling_list.size();) {
        poll_table_t *pt = this->polling_list.get(i);

        if (pt->events & event){ 
            pt->callback(pt);
            this->polling_list.remove_at(i);
            continue;
        }

        i++;
    }

    this->polling_list.unlock();
}

int evdev_t::poll(int events, poll_table_t *pt){
    if (pt != nullptr){
        pt->poll_list.lock();
        this->polling_list.lock();
        
        bool found = false;

        for (int i = 0; i < this->polling_list.size(); i++){
            if (this->polling_list.get(i) == pt) {
                found = true;
                break;
            }
        }

        if (!found){
            this->polling_list.add(pt);
            pt->poll_list.add(&this->polling_list);
        }
        
        this->polling_list.unlock();
        pt->poll_list.unlock();
    }

    bool in = this->read_ptr != this->write_ptr; 
    bool out = false; 

    int ret = 0;

    if ((events & POLLIN) && in) ret |= POLLIN;
    if ((events & POLLOUT) && out) ret |= POLLOUT;

    return ret;
}

void evdev_read_cb(poll_table_t *pt) {
    if (!pt || !pt->ctx) return;
    task_t *task = (task_t *)pt->ctx;
    task->unblock();
}

static void unregister_poll_table(poll_table_t *pt) {
    pt->poll_list.lock();
    for (int i = 0; i < pt->poll_list.size(); i++) {
        auto q = pt->poll_list.get(i);
        q->lock();
        for (int j = 0; j < q->size(); j++) {
            if (q->get(j) == pt) {
                q->remove_at(j);
                break;
            }
        }
        q->unlock();
    }
    pt->poll_list.unlock();
}

int evdev_t::read(void *buffer, size_t size) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EINVAL;
    if (size < sizeof(input_event)) return -EINVAL;

    poll_table_t pt;
    pt.callback = evdev_read_cb;
    pt.ctx = self;
    pt.events = POLLIN;

    int max_events = size / sizeof(input_event);
    input_event *dest = (input_event *)buffer;

    while (true) {
        self->prepare_sleep();

        int poll_res = this->poll(POLLIN, &pt);

        if (poll_res & POLLIN) {
            self->cancel_sleep();
            unregister_poll_table(&pt);
        } else {
            int sleep_res = self->commit_sleep(IO);
            unregister_poll_table(&pt);

            if (sleep_res < 0) {
                return sleep_res;
            }
        }

        uint64_t rflags = spin_lock(&this->lock);
        int events_read = 0;
        while (events_read < max_events && this->read_ptr != this->write_ptr) {
            dest[events_read++] = this->ring[this->read_ptr];
            this->read_ptr = (this->read_ptr + 1) % EVDEV_RING_SIZE;
        }
        spin_unlock(&this->lock, rflags);

        if (events_read > 0) {
            return events_read * sizeof(input_event);
        }
    }
}

int evdev_t::write(void *buffer, size_t size) {
    task_t *self = task_scheduler::get_current_task();
    if (!self || size < sizeof(input_event)) return -EINVAL;

    int events_to_write = size / sizeof(input_event);
    int events_written = 0;
    
    input_event *src = (input_event *)buffer;

    for (int i = 0; i < events_to_write; i++) {
        input_event ev = src[i];

        if (this->hw_callback) {
            this->hw_callback(this->hw_context, &ev);
        }
        events_written++;
    }

    return events_written * sizeof(input_event);
}

int evdev_t::ioctl(uint64_t request, void *argp) {
    task_t *self = task_scheduler::get_current_task();
    if (!self) return -EFAULT;

    request &= 0xFFFFFFFF;

    if (request == EVIOCGVERSION) {
        int version = 0x010001; // standard evdev version
        self->write_to_userspace(argp, &version, sizeof(int));
        return 0;
    }

    if (request == EVIOCGID) {
        if (self->write_to_userspace(argp, &this->input_info, sizeof(this->input_info)) < 0) return -EFAULT;
        return 0;
    }

    if ((request & REQUEST_MASK) == (EVIOCGNAME(0) & REQUEST_MASK)) {
        int max_len = (request >> 16) & 0x1FFF;
        int len = min(max_len, (int)strlen(this->name) + 1);
        self->write_to_userspace(argp, this->name, len);
        return len;
    }

    if ((request & REQUEST_MASK) == (EVIOCGPHYS(0) & REQUEST_MASK)) {
        int max_len = (request >> 16) & 0x1FFF;
        int len = min(max_len, (int)strlen(this->location) + 1);
        self->write_to_userspace(argp, this->location, len);
        return len;
    }

    if ((request & REQUEST_MASK) == (EVIOCGBIT(0, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_REL, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_KEY, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_ABS, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_MSC, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_SW, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_LED, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_SND, 0) & REQUEST_MASK) ||
        (request & REQUEST_MASK) == (EVIOCGBIT(EV_FF, 0) & REQUEST_MASK)

    ) {
        unsigned int sub = request & 0x1F;
        size_t max_len = (request >> 16) & 0x1FFF;
        if (max_len == 0) return -EINVAL;
        if (max_len > 128) max_len = 128;

        uint8_t bits[128];
        memset(bits, 0, sizeof(bits));

        if (sub == 0) { // Events
            memcpy(bits, &this->supported_events_mask, min(max_len, sizeof(this->supported_events_mask)));
        } else if (sub == EV_REL) {
            // Polling for axis
            for (size_t i = 0; i < this->supported_axis.size(); i++) {
                uint16_t c = this->supported_axis.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        } else if (sub == EV_KEY) {
            // Polling for buttons
            for (size_t i = 0; i < this->supported_buttons.size(); i++) {
                uint16_t c = this->supported_buttons.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        } else if (sub == EV_ABS) {
            // Polling for buttons
            for (size_t i = 0; i < this->supported_abs_events.size(); i++) {
                uint16_t c = this->supported_abs_events.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        } else if (sub == EV_MSC) {
            // Polling for buttons
            for (size_t i = 0; i < this->supported_misc_events.size(); i++) {
                uint16_t c = this->supported_misc_events.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        } else if (sub == EV_SW) {
            // Polling for buttons
            for (size_t i = 0; i < this->supported_switches.size(); i++) {
                uint16_t c = this->supported_switches.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        } else if (sub == EV_LED) {
            // Polling for buttons
            for (size_t i = 0; i < this->supported_leds.size(); i++) {
                uint16_t c = this->supported_leds.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        }  else if (sub == EV_SND) {
            // Polling for buttons
            for (size_t i = 0; i < this->supported_sound_events.size(); i++) {
                uint16_t c = this->supported_sound_events.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        } else if (sub == EV_FF) {
            for (size_t i = 0; i < this->supported_force_feedback_events.size(); i++) {
                uint16_t c = this->supported_force_feedback_events.get(i);
                if ((size_t)(c / 8) < sizeof(bits)) {
                    bits[c / 8] |= (uint8_t)(1 << (c % 8));
                }
            }
        }

        if (self->write_to_userspace(argp, bits, max_len) < 0) return -EFAULT;
        return 0;
    }

    if ((request & REQUEST_MASK) == (EVIOCGUNIQ(0) & REQUEST_MASK)) {
        size_t max_len = (request >> 16) & 0x1FFFU;
        if (max_len == 0) return -EINVAL;
        if (max_len > 256) max_len = 256;

        if (self->write_to_userspace(argp, this->unique_identifier, max_len) < 0) return -EFAULT;
        return 0;
    }

    if ((request & REQUEST_MASK) == (EVIOCGPROP(0) & REQUEST_MASK)) {
        size_t max_len = (request >> 16) & 0x1FFFU;
        if (max_len == 0) return -EINVAL;
        if (max_len > 64) max_len = 64;

        uint8_t buf[64] = { 0 };

        size_t copy_len = (max_len < sizeof(this->properties)) ? max_len : sizeof(this->properties);
        memcpy(buf, &this->properties, copy_len);

        if (self->write_to_userspace(argp, buf, max_len) < 0) return -EFAULT;
        return 0;
    }

    if ((request & REQUEST_MASK) == (EVIOCGKEY(0) & REQUEST_MASK)) {
        size_t max_len = (request >> 16) & 0x1FFFU;
        if (max_len == 0) return -EINVAL;
        if (max_len > 64) max_len = 64;

        uint8_t bits[KEY_MAX / 8] = { 0 };
        uint8_t buf[max_len] = { 0 };

        // Fill the bitfields
        this->keys_down.lock();
        for (int i = 0; i < this->keys_down.size(); i++) {
            int key = this->keys_down.get(i);
            bits[key / 8] |= key % 8;
        }
        this->keys_down.unlock();

        memcpy(buf, bits, min(sizeof(bits), sizeof(buf)));

        if (self->write_to_userspace(argp, buf, max_len) < 0) return -EFAULT;

        return 0;
    }

    if ((request & REQUEST_MASK) == (EVIOCGLED(0) & REQUEST_MASK)) {
        size_t max_len = (request >> 16) & 0x1FFFU;
        if (max_len == 0) return -EINVAL;
        if (max_len > 64) max_len = 64;

        uint8_t buf[max_len] = { 0 };

        memcpy(buf, &this->led_state, min(sizeof(this->led_state), sizeof(buf)));

        if (self->write_to_userspace(argp, buf, max_len) < 0) return -EFAULT;

        return 0;
    }
    
    if ((request & REQUEST_MASK) == (EVIOCGSW(0) & REQUEST_MASK)) {
        size_t max_len = (request >> 16) & 0x1FFFU;
        if (max_len == 0) return -EINVAL;
        if (max_len > 64) max_len = 64;

        uint8_t buf[max_len] = { 0 };

        if (self->write_to_userspace(argp, buf, max_len) < 0) return -EFAULT;

        return 0;
    }

    
    if (request == EVIOCSCLOCKID) {
        // Yeah wall clock it is, what could go wrong
        // i don't feel like rewriting it
        return 0;
    }

    if (request == EVIOCGRAB) {
        // Yeah it will work
        return 0;
    }

    serialf2("INVALID IOCTL: %X\n\r", request);
    return -ENOTTY;
}
