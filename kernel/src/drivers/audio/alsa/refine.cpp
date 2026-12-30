#include <drivers/audio/common.h>
#include <kerrno.h>
#include <kstdio.h>


static const struct { uint32_t bit; uint32_t rate; } alsa_rate_table[] = {
    { SNDRV_PCM_RATE_8000,   8000   }, { SNDRV_PCM_RATE_11025,  11025  },
    { SNDRV_PCM_RATE_16000,  16000  }, { SNDRV_PCM_RATE_22050,  22050  },
    { SNDRV_PCM_RATE_32000,  32000  }, { SNDRV_PCM_RATE_44100,  44100  },
    { SNDRV_PCM_RATE_48000,  48000  }, { SNDRV_PCM_RATE_64000,  64000  },
    { SNDRV_PCM_RATE_88200,  88200  }, { SNDRV_PCM_RATE_96000,  96000  },
    { SNDRV_PCM_RATE_176400, 176400 }, { SNDRV_PCM_RATE_192000, 192000 },
};

static inline snd_mask *hw_mask(snd_pcm_hw_params *p, int v) {
    return &p->masks[v - SNDRV_PCM_HW_PARAM_FIRST_MASK];
}

static inline snd_interval *hw_int(snd_pcm_hw_params *p, int v) {
    return &p->intervals[v - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
}

static uint32_t fmt_phys_bits(int fmt) {
    switch (fmt) {
        case SNDRV_PCM_FORMAT_S8:
        case SNDRV_PCM_FORMAT_U8:     return 8;
        case SNDRV_PCM_FORMAT_S16_LE: return 16;
        case SNDRV_PCM_FORMAT_S24_LE:
        case SNDRV_PCM_FORMAT_S32_LE: return 32;
        default:                      return 0;
    }
}

static uint32_t fmt_sig_bits(int fmt) {
    switch (fmt) {
        case SNDRV_PCM_FORMAT_S8:
        case SNDRV_PCM_FORMAT_U8:     return 8;
        case SNDRV_PCM_FORMAT_S16_LE: return 16;
        case SNDRV_PCM_FORMAT_S24_LE: return 24;
        case SNDRV_PCM_FORMAT_S32_LE: return 32;
        default:                      return 0;
    }
}

static uint32_t muldiv_clamp(uint32_t a, uint32_t b, uint32_t den, bool ceil_mode) {
    if (den == 0) return UINT32_MAX;
    uint64_t num = (uint64_t)a * b;
    uint64_t q = ceil_mode ? ((num + den - 1) / den) : (num / den);
    return (q > UINT32_MAX) ? UINT32_MAX : (uint32_t)q;
}

static int mask_intersect(snd_pcm_hw_params *p, int var, uint32_t allowed) {
    snd_mask *m = hw_mask(p, var);
    bool changed = false;

    uint32_t old = m->bits[0];
    m->bits[0] &= allowed;
    if (m->bits[0] != old) changed = true;

    for (int i = 1; i < 8; i++) {
        if (m->bits[i]) { m->bits[i] = 0; changed = true; }
    }
    if (!m->bits[0]) return -EINVAL;
    if (changed) p->cmask |= (1U << var);
    return changed ? 1 : 0;
}

static int interval_refine(snd_pcm_hw_params *p, int var, uint64_t lo, uint64_t hi) {
    snd_interval *it = hw_int(p, var);
    if (it->empty) return -EINVAL;

    bool changed = false;
    if (it->openmin) {
        if (it->min == UINT32_MAX) return -EINVAL;
        it->min++;
        it->openmin = 0;
        changed = true;
    }
    if (it->openmax) {
        if (it->max == 0) return -EINVAL;
        it->max--;
        it->openmax = 0;
        changed = true;
    }
    if (!it->integer) { it->integer = 1; changed = true; }

    uint32_t clo = (lo > UINT32_MAX) ? UINT32_MAX : (uint32_t)lo;
    uint32_t chi = (hi > UINT32_MAX) ? UINT32_MAX : (uint32_t)hi;
    if (clo > it->min) { it->min = clo; changed = true; }
    if (chi < it->max) { it->max = chi; changed = true; }

    if (it->min > it->max) {
        it->empty = 1;
        return -EINVAL;
    }
    if (changed) p->cmask |= (1U << var);
    return changed ? 1 : 0;
}

// Enforces: C = (A * B) / div_k
static int refine_muldiv(snd_pcm_hw_params *p, int vc, int va, int vb,
                         uint32_t div_k, bool approx = false) {
    snd_interval *a = hw_int(p, va), *b = hw_int(p, vb), *c = hw_int(p, vc);
    int ch = 0, r;

    uint32_t c_lo = muldiv_clamp(a->min, b->min, div_k, !approx);
    uint32_t c_hi = muldiv_clamp(a->max, b->max, div_k, approx);
    if ((r = interval_refine(p, vc, c_lo, c_hi)) < 0) return r;
    ch |= r;

    if (b->max > 0) {
        uint32_t a_lo = muldiv_clamp(c->min, div_k, b->max, !approx);
        uint32_t a_hi = b->min ? muldiv_clamp(c->max, div_k, b->min, approx) : UINT32_MAX;
        if ((r = interval_refine(p, va, a_lo, a_hi)) < 0) return r;
        ch |= r;
    }

    if (a->max > 0) {
        uint32_t b_lo = muldiv_clamp(c->min, div_k, a->max, !approx);
        uint32_t b_hi = a->min ? muldiv_clamp(c->max, div_k, a->min, approx) : UINT32_MAX;
        if ((r = interval_refine(p, vb, b_lo, b_hi)) < 0) return r;
        ch |= r;
    }

    return ch;
}

static int refine_align(snd_pcm_hw_params *p, int var, uint32_t align) {
    if (align <= 1) return 0;
    snd_interval *it = hw_int(p, var);
    if (it->empty) return -EINVAL;

    uint64_t lo = (((uint64_t)it->min + align - 1) / align) * align;
    uint64_t hi = ((uint64_t)it->max / align) * align;
    if (lo > hi) {
        it->empty = 1;
        return -EINVAL;
    }
    return interval_refine(p, var, lo, hi);
}

static int refine_rates(snd_pcm_hw_params *p, uint32_t rates_mask) {
    snd_interval *rate = hw_int(p, SNDRV_PCM_HW_PARAM_RATE);
    uint32_t lo = UINT32_MAX, hi = 0;

    for (const auto &e : alsa_rate_table) {
        if ((rates_mask & e.bit) && e.rate >= rate->min && e.rate <= rate->max) {
            if (e.rate < lo) lo = e.rate;
            if (e.rate > hi) hi = e.rate;
        }
    }
    if (lo > hi) return -EINVAL;
    return interval_refine(p, SNDRV_PCM_HW_PARAM_RATE, lo, hi);
}

int alsa_hw_refine(const snd_pcm_hardware &hw, snd_pcm_hw_params *p) {
    p->cmask = 0;
    int r;

    if ((r = mask_intersect(p, SNDRV_PCM_HW_PARAM_ACCESS,    (1U << 3))) < 0) return r;
    if ((r = mask_intersect(p, SNDRV_PCM_HW_PARAM_FORMAT,    (uint32_t)hw.formats)) < 0) return r;
    if ((r = mask_intersect(p, SNDRV_PCM_HW_PARAM_SUBFORMAT, (1U << 0))) < 0) return r;

    if ((r = interval_refine(p, SNDRV_PCM_HW_PARAM_CHANNELS,     hw.channels_min,     hw.channels_max)) < 0) return r;
    if ((r = interval_refine(p, SNDRV_PCM_HW_PARAM_RATE,         hw.rate_min,         hw.rate_max)) < 0) return r;
    if ((r = interval_refine(p, SNDRV_PCM_HW_PARAM_PERIODS,      hw.periods_min,      hw.periods_max)) < 0) return r;
    if ((r = interval_refine(p, SNDRV_PCM_HW_PARAM_PERIOD_BYTES, hw.period_bytes_min, hw.period_bytes_max)) < 0) return r;
    if ((r = interval_refine(p, SNDRV_PCM_HW_PARAM_BUFFER_BYTES,
                             (uint64_t)hw.period_bytes_min * hw.periods_min, hw.buffer_bytes_max)) < 0) return r;
    if ((r = refine_rates(p, hw.rates)) < 0) return r;

    for (int iter = 0; iter < 16; iter++) {
        int ch = 0;

        snd_mask *fm = hw_mask(p, SNDRV_PCM_HW_PARAM_FORMAT);
        snd_interval *sb = hw_int(p, SNDRV_PCM_HW_PARAM_SAMPLE_BITS);
        uint32_t min_b = UINT32_MAX, max_b = 0;
        for (int f = 0; f < 32; f++) {
            if (!(fm->bits[0] & (1U << f))) continue;
            uint32_t pb = fmt_phys_bits(f);
            if (pb < sb->min || pb > sb->max) {
                fm->bits[0] &= ~(1U << f);
                p->cmask |= (1U << SNDRV_PCM_HW_PARAM_FORMAT);
                ch = 1;
            } else {
                if (pb < min_b) min_b = pb;
                if (pb > max_b) max_b = pb;
            }
        }
        if (!fm->bits[0]) return -EINVAL;
        if ((r = interval_refine(p, SNDRV_PCM_HW_PARAM_SAMPLE_BITS, min_b, max_b)) < 0) return r;
        ch |= r;

        if ((r = refine_muldiv(p, SNDRV_PCM_HW_PARAM_FRAME_BITS,   SNDRV_PCM_HW_PARAM_SAMPLE_BITS,  SNDRV_PCM_HW_PARAM_CHANNELS,   1)) < 0) return r;
        ch |= r;
        if ((r = refine_muldiv(p, SNDRV_PCM_HW_PARAM_PERIOD_BYTES, SNDRV_PCM_HW_PARAM_PERIOD_SIZE,  SNDRV_PCM_HW_PARAM_FRAME_BITS, 8)) < 0) return r;
        ch |= r;
        if ((r = refine_muldiv(p, SNDRV_PCM_HW_PARAM_BUFFER_BYTES, SNDRV_PCM_HW_PARAM_BUFFER_SIZE,  SNDRV_PCM_HW_PARAM_FRAME_BITS, 8)) < 0) return r;
        ch |= r;
        if ((r = refine_muldiv(p, SNDRV_PCM_HW_PARAM_BUFFER_SIZE,  SNDRV_PCM_HW_PARAM_PERIOD_SIZE,  SNDRV_PCM_HW_PARAM_PERIODS,    1)) < 0) return r;
        ch |= r;
        if ((r = refine_muldiv(p, SNDRV_PCM_HW_PARAM_BUFFER_BYTES, SNDRV_PCM_HW_PARAM_PERIOD_BYTES, SNDRV_PCM_HW_PARAM_PERIODS,    1)) < 0) return r;
        ch |= r;
        if ((r = refine_muldiv(p, SNDRV_PCM_HW_PARAM_PERIOD_SIZE,  SNDRV_PCM_HW_PARAM_PERIOD_TIME,  SNDRV_PCM_HW_PARAM_RATE, 1000000, true)) < 0) return r;
        ch |= r;
        if ((r = refine_muldiv(p, SNDRV_PCM_HW_PARAM_BUFFER_SIZE,  SNDRV_PCM_HW_PARAM_BUFFER_TIME,  SNDRV_PCM_HW_PARAM_RATE, 1000000, true)) < 0) return r;
        ch |= r;
        if ((r = refine_rates(p, hw.rates)) < 0) return r;
        ch |= r;

        if (!ch) break;
    }
    
    p->rmask     = 0;
    p->info      = hw.info;
    p->fifo_size = 0;

    snd_interval *rate = hw_int(p, SNDRV_PCM_HW_PARAM_RATE);
    if (rate->min == rate->max) {
        p->rate_num = rate->min;
        p->rate_den = 1;
    }

    uint32_t fb = hw_mask(p, SNDRV_PCM_HW_PARAM_FORMAT)->bits[0];
    if (fb && (fb & (fb - 1)) == 0) p->msbits = fmt_sig_bits(__builtin_ctz(fb));
    return 0;
}

int alsa_hw_params(alsa_pcm_node_t *pcm, const snd_pcm_hardware &hw, snd_pcm_hw_params *p) {
    int r;
    if ((r = alsa_hw_refine(hw, p)) < 0) return r;

    const int mask_vars[] = { SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_HW_PARAM_SUBFORMAT };
    for (int v : mask_vars) {
        uint32_t m = hw_mask(p, v)->bits[0];
        if (!m) return -EINVAL;
        if ((r = mask_intersect(p, v, 1U << __builtin_ctz(m))) < 0) return r;
    }
    if ((r = alsa_hw_refine(hw, p)) < 0) return r;

    auto pick = [&](int var, uint32_t pref) -> int {
        snd_interval *it = hw_int(p, var);
        uint32_t val = (pref >= it->min && pref <= it->max) ? pref : it->min;
        int res = interval_refine(p, var, val, val);
        return (res < 0) ? res : alsa_hw_refine(hw, p);
    };

    if ((r = pick(SNDRV_PCM_HW_PARAM_CHANNELS, 2)) < 0) return r;
    if ((r = pick(SNDRV_PCM_HW_PARAM_RATE, 48000)) < 0) return r;
    if ((r = pick(SNDRV_PCM_HW_PARAM_PERIODS, 8)) < 0) return r;

    snd_interval *pb = hw_int(p, SNDRV_PCM_HW_PARAM_PERIOD_BYTES);
    uint32_t frame_bytes = hw_int(p, SNDRV_PCM_HW_PARAM_FRAME_BITS)->min / 8;
    uint32_t align = (hw.period_align > frame_bytes) ? hw.period_align : frame_bytes;
    if (align == 0) align = 1;

    uint32_t pref_pb = 32768;
    uint32_t target = (pb->min <= pref_pb && pref_pb <= pb->max) ? pref_pb : pb->max;
    target = ((target + align - 1) / align) * align;
    if (target > pb->max) target = (pb->max / align) * align;
    if (target < pb->min) target = pb->min;

    if ((r = interval_refine(p, SNDRV_PCM_HW_PARAM_PERIOD_BYTES, target, target)) < 0) return r;
    if ((r = alsa_hw_refine(hw, p)) < 0) return r;

    snd_pcm_runtime_params rt = {};
    rt.format       = __builtin_ctz(hw_mask(p, SNDRV_PCM_HW_PARAM_FORMAT)->bits[0]);
    rt.rate         = hw_int(p, SNDRV_PCM_HW_PARAM_RATE)->min;
    rt.channels     = hw_int(p, SNDRV_PCM_HW_PARAM_CHANNELS)->min;
    rt.frame_bytes  = frame_bytes;
    rt.periods      = hw_int(p, SNDRV_PCM_HW_PARAM_PERIODS)->min;
    rt.period_bytes = hw_int(p, SNDRV_PCM_HW_PARAM_PERIOD_BYTES)->min;
    rt.buffer_bytes = rt.periods * rt.period_bytes;

    if ((r = pcm->driver->pcm_hw_params(pcm->device, pcm->stream, rt)) < 0) return r;

    pcm->params          = rt;
    pcm->period_frames   = rt.period_bytes / rt.frame_bytes;
    pcm->buffer_frames   = rt.buffer_bytes / rt.frame_bytes;
    pcm->start_threshold = (pcm->buffer_frames >= pcm->period_frames * 2)
                         ? (pcm->period_frames * 2) : pcm->period_frames;
    pcm->stop_threshold  = pcm->buffer_frames;
    pcm->avail_min       = pcm->period_frames;
    pcm->boundary        = pcm->buffer_frames << 16;
    pcm->appl_ptr        = 0;
    pcm->hw_ptr          = 0;
    pcm->state           = SNDRV_PCM_STATE_SETUP;
    return 0;
}