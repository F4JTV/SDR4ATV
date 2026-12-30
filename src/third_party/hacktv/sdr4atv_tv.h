/* SDR4ATV - thin C interface to the hacktv signal generator, so that the
 * C++ application does not have to include the hacktv headers.
 *
 * Copyright SDR4ATV Contributors, GPL-3.0-or-later. */
#ifndef SDR4ATV_TV_H
#define SDR4ATV_TV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sdr4atv_tv sdr4atv_tv;

/* Systems */
#define SDR4ATV_TV_PAL_BG  0
#define SDR4ATV_TV_SECAM_L 1
#define SDR4ATV_TV_PAL_FM  2 /* FM-ATV: PAL video frequency modulated, sound subcarrier */

/* What one instance renders */
#define SDR4ATV_TV_ALL         0 /* picture and sound, as hacktv */
#define SDR4ATV_TV_VIDEO_ONLY  1 /* picture (real vision envelope), no sound carriers */
#define SDR4ATV_TV_AUDIO_ONLY  2 /* sound carriers only */

typedef struct {
	int system;
	int render;
	int sample_rate;          /* Hz, the pixel rate is the same */
	int colour;               /* 0 = monochrome */
	int sound;                /* 0 = no sound carriers at all */
	int nicam;                /* 0 = no NICAM carrier */
	int vsb_filter;           /* hacktv's own VSB filter (for comparisons) */
	const char *teletext;     /* .tti file or directory, NULL = none */
	const char *teletext_label;
	/* Teletext packets made by the application (42 bytes) instead of .tti
	 * files: returns 0 when there is no packet for this line */
	int (*teletext_packet)(void *ctx, int frame, int line, uint8_t *packet);
	void *teletext_ctx;
	const char *wss;          /* hacktv WSS mode ("auto", "4:3", "16:9"...), NULL = none */
	/* SDR4ATV_TV_PAL_FM only (rendered with SDR4ATV_TV_ALL): */
	double fm_deviation;      /* Hz peak-to-peak for 1 V (sync tip to white) at the
	                           * CCIR 405-1 pre-emphasis cross-over frequency */
	double fm_subcarrier;     /* sound subcarrier frequency, Hz */
	int fm_external;          /* lines are the baseband (I); the caller calls
	                           * sdr4atv_tv_fm_modulate() (from another thread) */
} sdr4atv_tv_config;

/* Picture: 0x00RRGGBB pixels, active_width x active_lines, valid until the
 * next call. ratio: display aspect ratio of the picture (4/3, 16/9). */
typedef const uint32_t *(*sdr4atv_tv_read_video)(void *ctx, float *ratio);
/* Sound: interleaved stereo 16-bit samples at 32 kHz, valid until the next call. */
typedef const int16_t *(*sdr4atv_tv_read_audio)(void *ctx, size_t *frames);

sdr4atv_tv *sdr4atv_tv_open(const sdr4atv_tv_config *cfg, sdr4atv_tv_read_video rv,
                          sdr4atv_tv_read_audio ra, void *ctx);
void sdr4atv_tv_close(sdr4atv_tv *tv);

/* Next line: interleaved I/Q 16-bit samples, *samples complex samples. */
const int16_t *sdr4atv_tv_next_line(sdr4atv_tv *tv, size_t *samples);

/* FM-ATV with fm_external: frequency-modulates interleaved I/Q samples in
 * place (I is the baseband input), in the order of the lines */
void sdr4atv_tv_fm_modulate(sdr4atv_tv *tv, int16_t *iq, size_t samples);

int sdr4atv_tv_line_width(const sdr4atv_tv *tv);
int sdr4atv_tv_active_width(const sdr4atv_tv *tv);
int sdr4atv_tv_active_lines(const sdr4atv_tv *tv);
int sdr4atv_tv_lines(const sdr4atv_tv *tv);
/* Frame and line number (1-based) of the last line returned */
int sdr4atv_tv_frame(const sdr4atv_tv *tv);
int sdr4atv_tv_line(const sdr4atv_tv *tv);

/* Carrier frequencies relative to the vision carrier (Hz), 0 = absent */
/* Lowest vision envelope sample to transmit (int16 units): 3 % of the sync
 * tip for negative modulation, INT16_MIN (no limit) otherwise */
int sdr4atv_tv_min_envelope(const sdr4atv_tv *tv);

double sdr4atv_tv_sound_carrier(int system);
double sdr4atv_tv_nicam_carrier(int system);

#ifdef __cplusplus
}
#endif

#endif
