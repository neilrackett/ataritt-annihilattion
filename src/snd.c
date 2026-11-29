/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/*
 * Sound effects, played by STDL from ST-RAM, and the narration streamed
 * through STDL's ring device (see snd.h).
 */
#include <string.h>
#include <stdl/stdl.h>
#include "snd.h"
#include "data.h"
#include "tt.h"

int snd_enabled = 1;
static int cur_prio;
static uint32_t last_start;
static const int8_t* stream;
static int32_t stream_len, stream_next;

void snd_play(int id, int prio) {
    if (!snd_enabled || id < 0 || id >= sounds.n || !sounds.data)
        return;
    if (tt_sound_busy()) {
        /* let a sound play a moment before one of its own rank cuts it off */
        if (prio < cur_prio || (prio == cur_prio && HZ200 - last_start < 16))
            return;
    }
    cur_prio = prio;
    last_start = HZ200;
    tt_sound_play(sounds.data + sounds.ofs[id], (int32_t)sounds.len[id], sounds.rate[id]);
}

/* The narration, at 12517 Hz: STDL's ring device plays it, and the pump
 * calls stream_fill() for each half of its ring while the briefing's loop
 * flips */
static int stream_open;

static void stream_fill(void* userdata, uint8_t* out, int len) {
    int32_t n = stream_len - stream_next;
    (void)userdata;
    if (n < 0)
        n = 0;
    if (n > len)
        n = len;
    memcpy(out, stream + stream_next, (size_t)n);
    memset(out + n, 0, (size_t)(len - n));
    stream_next += len;
}

void snd_stream(const int8_t* data, int32_t len) {
    STDL_AudioSpec want;
    snd_stop();
    if (!snd_enabled)
        return;
    memset(&want, 0, sizeof want);
    want.freq = 12517;
    want.format = STDL_AUDIO_S8;
    want.channels = 1;
    want.callback = stream_fill;
    stream = data;
    stream_len = len;
    stream_next = 0;
    if (STDL_OpenAudio(&want, 0) < 0)
        return;
    stream_open = 1;
    cur_prio = 9;
    STDL_PauseAudio(0);
}

void snd_stream_update(void) {
    /* the ring, two halves of 4096 bytes at most, has played it all once
     * that much silence has gone in after it */
    if (stream_open && stream_next - 2 * 4096 >= stream_len)
        snd_stop();
}

void snd_stop(void) {
    if (stream_open) {
        STDL_CloseAudio();
        stream_open = 0;
    }
    tt_sound_stop();
    cur_prio = 0;
}
