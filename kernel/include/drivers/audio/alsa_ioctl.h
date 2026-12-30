#pragma once
#include <ioctl.h>

enum {
	SNDRV_PCM_CLASS_GENERIC = 0,	/* standard mono or stereo device */
	SNDRV_PCM_CLASS_MULTI,		/* multichannel device */
	SNDRV_PCM_CLASS_MODEM,		/* software modem class */
	SNDRV_PCM_CLASS_DIGITIZER,	/* digitizer class */
	/* Don't forget to change the following: */
	SNDRV_PCM_CLASS_LAST = SNDRV_PCM_CLASS_DIGITIZER,
};

enum {
	SNDRV_PCM_SUBCLASS_GENERIC_MIX = 0, /* mono or stereo subdevices are mixed together */
	SNDRV_PCM_SUBCLASS_MULTI_MIX,	/* multichannel subdevices are mixed together */
	/* Don't forget to change the following: */
	SNDRV_PCM_SUBCLASS_LAST = SNDRV_PCM_SUBCLASS_MULTI_MIX,
};


struct snd_ctl_card_info {
	int card;			/* card number */
	int pad;			/* reserved for future (was type) */
	unsigned char id[16];		/* ID of card (user selectable) */
	unsigned char driver[16];	/* Driver name */
	unsigned char name[32];		/* Short name of soundcard */
	unsigned char longname[80];	/* name + info text about soundcard */
	unsigned char reserved_[16];	/* reserved for future (was ID of mixer) */
	unsigned char mixername[80];	/* visual mixer identification */
	unsigned char components[128];	/* card components / fine identification, delimited with one space (AC97 etc..) */
};

struct snd_pcm_info {
	unsigned int device;		/* RO/WR (control): device number */
	unsigned int subdevice;		/* RO/WR (control): subdevice number */
	int stream;			/* RO/WR (control): stream direction */
	int card;			/* R: card number */
	unsigned char id[64];		/* ID (user selectable) */
	unsigned char name[80];		/* name of this device */
	unsigned char subname[32];	/* subdevice name */
	int dev_class;			/* SNDRV_PCM_CLASS_* */
	int dev_subclass;		/* SNDRV_PCM_SUBCLASS_* */
	unsigned int subdevices_count;
	unsigned int subdevices_avail;
	unsigned char pad1[16];		/* was: hardware synchronization ID */
	unsigned char reserved[64];	/* reserved for future... */
};

#define	SNDRV_PCM_HW_PARAM_ACCESS	0	/* Access type */
#define	SNDRV_PCM_HW_PARAM_FORMAT	1	/* Format */
#define	SNDRV_PCM_HW_PARAM_SUBFORMAT	2	/* Subformat */
#define	SNDRV_PCM_HW_PARAM_FIRST_MASK	SNDRV_PCM_HW_PARAM_ACCESS
#define	SNDRV_PCM_HW_PARAM_LAST_MASK	SNDRV_PCM_HW_PARAM_SUBFORMAT

#define	SNDRV_PCM_HW_PARAM_SAMPLE_BITS	8	/* Bits per sample */
#define	SNDRV_PCM_HW_PARAM_FRAME_BITS	9	/* Bits per frame */
#define	SNDRV_PCM_HW_PARAM_CHANNELS	10	/* Channels */
#define	SNDRV_PCM_HW_PARAM_RATE		11	/* Approx rate */
#define	SNDRV_PCM_HW_PARAM_PERIOD_TIME	12	/* Approx distance between
						 * interrupts in us
						 */
#define	SNDRV_PCM_HW_PARAM_PERIOD_SIZE	13	/* Approx frames between
						 * interrupts
						 */
#define	SNDRV_PCM_HW_PARAM_PERIOD_BYTES	14	/* Approx bytes between
						 * interrupts
						 */
#define	SNDRV_PCM_HW_PARAM_PERIODS	15	/* Approx interrupts per
						 * buffer
						 */
#define	SNDRV_PCM_HW_PARAM_BUFFER_TIME	16	/* Approx duration of buffer
						 * in us
						 */
#define	SNDRV_PCM_HW_PARAM_BUFFER_SIZE	17	/* Size of buffer in frames */
#define	SNDRV_PCM_HW_PARAM_BUFFER_BYTES	18	/* Size of buffer in bytes */
#define	SNDRV_PCM_HW_PARAM_TICK_TIME	19	/* Approx tick duration in us */
#define	SNDRV_PCM_HW_PARAM_FIRST_INTERVAL	SNDRV_PCM_HW_PARAM_SAMPLE_BITS
#define	SNDRV_PCM_HW_PARAM_LAST_INTERVAL	SNDRV_PCM_HW_PARAM_TICK_TIME

#define SNDRV_PCM_HW_PARAMS_NORESAMPLE	(1<<0)	/* avoid rate resampling */
#define SNDRV_PCM_HW_PARAMS_EXPORT_BUFFER	(1<<1)	/* export buffer */
#define SNDRV_PCM_HW_PARAMS_NO_PERIOD_WAKEUP	(1<<2)	/* disable period wakeups */
#define SNDRV_PCM_HW_PARAMS_NO_DRAIN_SILENCE	(1<<3)	/* suppress drain with the filling
							 * of the silence samples
							 */
#define SNDRV_MASK_MAX	256

struct snd_mask {
	uint32_t bits[(SNDRV_MASK_MAX+31)/32];
};

struct snd_interval {
	unsigned int min, max;
	unsigned int openmin:1,
		     openmax:1,
		     integer:1,
		     empty:1;
};

typedef unsigned long snd_pcm_uframes_t;

struct snd_pcm_hw_params {
	unsigned int flags;
	struct snd_mask masks[SNDRV_PCM_HW_PARAM_LAST_MASK -
			       SNDRV_PCM_HW_PARAM_FIRST_MASK + 1];
	struct snd_mask mres[5];	/* reserved masks */
	struct snd_interval intervals[SNDRV_PCM_HW_PARAM_LAST_INTERVAL -
				        SNDRV_PCM_HW_PARAM_FIRST_INTERVAL + 1];
	struct snd_interval ires[9];	/* reserved intervals */
	unsigned int rmask;		/* W: requested masks */
	unsigned int cmask;		/* R: changed masks */
	unsigned int info;		/* R: Info flags for returned setup */
	unsigned int msbits;		/* R: used most significant bits (in sample bit-width) */
	unsigned int rate_num;		/* R: rate numerator */
	unsigned int rate_den;		/* R: rate denominator */
	snd_pcm_uframes_t fifo_size;	/* R: chip FIFO size in frames */
	unsigned char sync[16];		/* R: synchronization ID (perfect sync - one clock source) */
	unsigned char reserved[48];	/* reserved for future */
};


#define SNDRV_CTL_IOCTL_PVERSION _IOR('U', 0x00, int)
#define SNDRV_CTL_IOCTL_CARD_INFO	_IOR('U', 0x01, struct snd_ctl_card_info)
#define SNDRV_CTL_IOCTL_PCM_NEXT_DEVICE	_IOR('U', 0x30, int)
#define SNDRV_CTL_IOCTL_PCM_INFO	_IOWR('U', 0x31, struct snd_pcm_info)
#define SNDRV_CTL_IOCTL_PCM_PREFER_SUBDEVICE _IOW('U', 0x32, int)

#define SNDRV_PCM_IOCTL_PVERSION	_IOR('A', 0x00, int)
#define SNDRV_PCM_IOCTL_USER_PVERSION	_IOW('A', 0x04, int)
#define SNDRV_PCM_IOCTL_INFO		_IOR('A', 0x01, struct snd_pcm_info)
#define SNDRV_PCM_IOCTL_TTSTAMP		_IOW('A', 0x03, int)
#define SNDRV_PCM_IOCTL_HW_REFINE	_IOWR('A', 0x10, struct snd_pcm_hw_params)

typedef long snd_pcm_sframes_t;

enum {
	SNDRV_PCM_STATE_OPEN     = 0,
	SNDRV_PCM_STATE_SETUP    = 1,
	SNDRV_PCM_STATE_PREPARED = 2,
	SNDRV_PCM_STATE_RUNNING  = 3,
	SNDRV_PCM_STATE_XRUN     = 4,
	SNDRV_PCM_STATE_DRAINING = 5,
};

#define SNDRV_PCM_INFO_INTERLEAVED    (1U << 8)
#define SNDRV_PCM_INFO_BLOCK_TRANSFER (1U << 16)

#define SNDRV_PCM_SYNC_PTR_HWSYNC    (1U << 0)
#define SNDRV_PCM_SYNC_PTR_APPL      (1U << 1)
#define SNDRV_PCM_SYNC_PTR_AVAIL_MIN (1U << 2)

struct snd_pcm_sw_params {
	int32_t           tstamp_mode;
	uint32_t          period_step;
	uint32_t          sleep_min;
	uint32_t          pad0;
	snd_pcm_uframes_t avail_min;
	snd_pcm_uframes_t xfer_align;
	snd_pcm_uframes_t start_threshold;
	snd_pcm_uframes_t stop_threshold;
	snd_pcm_uframes_t silence_threshold;
	snd_pcm_uframes_t silence_size;
	snd_pcm_uframes_t boundary;
	uint32_t          proto;
	uint32_t          tstamp_type;
	unsigned char     reserved[56];
};

struct snd_pcm_mmap_status {
	int32_t           state;
	int32_t           pad1;
	snd_pcm_uframes_t hw_ptr;
	int64_t           tstamp_sec;
	int64_t           tstamp_nsec;
	int32_t           suspended_state;
	uint32_t          pad3;
	int64_t           audio_tstamp_sec;
	int64_t           audio_tstamp_nsec;
};

struct snd_pcm_mmap_control {
	snd_pcm_uframes_t appl_ptr;
	snd_pcm_uframes_t avail_min;
};

struct snd_pcm_sync_ptr {
	uint32_t flags;
	uint32_t pad0;
	union {
		struct snd_pcm_mmap_status status;
		unsigned char reserved[64];
	} s;
	union {
		struct snd_pcm_mmap_control control;
		unsigned char reserved[64];
	} c;
};

struct snd_xferi {
	snd_pcm_sframes_t result;
	void             *buf;
	snd_pcm_uframes_t frames;
};

#define SNDRV_PCM_IOCTL_TSTAMP        _IOW('A', 0x02, int)
#define SNDRV_PCM_IOCTL_HW_PARAMS     _IOWR('A', 0x11, struct snd_pcm_hw_params)
#define SNDRV_PCM_IOCTL_HW_FREE       _IO('A', 0x12)
#define SNDRV_PCM_IOCTL_SW_PARAMS     _IOWR('A', 0x13, struct snd_pcm_sw_params)
#define SNDRV_PCM_IOCTL_DELAY         _IOR('A', 0x21, snd_pcm_sframes_t)
#define SNDRV_PCM_IOCTL_HWSYNC        _IO('A', 0x22)
#define SNDRV_PCM_IOCTL_SYNC_PTR      _IOWR('A', 0x23, struct snd_pcm_sync_ptr)
#define SNDRV_PCM_IOCTL_PREPARE       _IO('A', 0x40)
#define SNDRV_PCM_IOCTL_RESET         _IO('A', 0x41)
#define SNDRV_PCM_IOCTL_START         _IO('A', 0x42)
#define SNDRV_PCM_IOCTL_DROP          _IO('A', 0x43)
#define SNDRV_PCM_IOCTL_DRAIN         _IO('A', 0x44)
#define SNDRV_PCM_IOCTL_WRITEI_FRAMES _IOW('A', 0x50, struct snd_xferi)

enum {
	SNDRV_CTL_ELEM_TYPE_NONE       = 0,
	SNDRV_CTL_ELEM_TYPE_BOOLEAN    = 1,
	SNDRV_CTL_ELEM_TYPE_INTEGER    = 2,
	SNDRV_CTL_ELEM_TYPE_ENUMERATED = 3,
	SNDRV_CTL_ELEM_TYPE_BYTES      = 4,
	SNDRV_CTL_ELEM_TYPE_IEC958     = 5,
	SNDRV_CTL_ELEM_TYPE_INTEGER64  = 6,
};

enum {
	SNDRV_CTL_ELEM_IFACE_CARD  = 0,
	SNDRV_CTL_ELEM_IFACE_HWDEP = 1,
	SNDRV_CTL_ELEM_IFACE_MIXER = 2,
	SNDRV_CTL_ELEM_IFACE_PCM   = 3,
};

#define SNDRV_CTL_ELEM_ACCESS_READ  (1U << 0)
#define SNDRV_CTL_ELEM_ACCESS_WRITE (1U << 1)

struct snd_ctl_elem_id {
	unsigned int  numid;
	int           iface;
	unsigned int  device;
	unsigned int  subdevice;
	unsigned char name[44];
	unsigned int  index;
};
static_assert(sizeof(snd_ctl_elem_id) == 64, "snd_ctl_elem_id ABI mismatch");

struct snd_ctl_elem_list {
	unsigned int            offset;
	unsigned int            space;
	unsigned int            used;
	unsigned int            count;
	struct snd_ctl_elem_id *pids;
	unsigned char           reserved[50];
};
static_assert(sizeof(snd_ctl_elem_list) == 80, "snd_ctl_elem_list ABI mismatch");

struct snd_ctl_elem_info {
	struct snd_ctl_elem_id id;
	int                    type;
	unsigned int           access;
	unsigned int           count;
	int                    owner;
	union {
		struct {
			long min;
			long max;
			long step;
		} integer;
		struct {
			long long min;
			long long max;
			long long step;
		} integer64;
		struct {
			unsigned int items;
			unsigned int item;
			char         name[64];
			uint64_t     names_ptr;
			unsigned int names_length;
		} enumerated;
		unsigned char reserved[128];
	} value;
	union {
		unsigned short  d[4];
		unsigned short *d_ptr;
	} dimen;
	unsigned char reserved[64 - 4 * sizeof(unsigned short)];
};
static_assert(sizeof(snd_ctl_elem_info) == 272, "snd_ctl_elem_info ABI mismatch");

struct snd_ctl_elem_value {
	struct snd_ctl_elem_id id;
	unsigned int           indirect : 1;
	union {
		union {
			long  value[128];
			long *value_ptr;
		} integer;
		union {
			long long  value[64];
			long long *value_ptr;
		} integer64;
		union {
			unsigned int  item[128];
			unsigned int *item_ptr;
		} enumerated;
		union {
			unsigned char  data[512];
			unsigned char *data_ptr;
		} bytes;
	} value;
	int64_t       tstamp_sec;
	int64_t       tstamp_nsec;
	unsigned char reserved[128 - 16];
};
static_assert(sizeof(snd_ctl_elem_value) == 1224, "snd_ctl_elem_value ABI mismatch");

#define SNDRV_CTL_IOCTL_ELEM_LIST        _IOWR('U', 0x10, struct snd_ctl_elem_list)
#define SNDRV_CTL_IOCTL_ELEM_INFO        _IOWR('U', 0x11, struct snd_ctl_elem_info)
#define SNDRV_CTL_IOCTL_ELEM_READ        _IOWR('U', 0x12, struct snd_ctl_elem_value)
#define SNDRV_CTL_IOCTL_ELEM_WRITE       _IOWR('U', 0x13, struct snd_ctl_elem_value)
#define SNDRV_CTL_IOCTL_SUBSCRIBE_EVENTS _IOWR('U', 0x16, int)