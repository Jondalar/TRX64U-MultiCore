// T275 S1, S2: the audio part of a screen's EDID as text (CTA-861 data blocks of the extensions, the name of the base block). Pure code on the bytes the application read with video_read_edid; the diag core's
// EDID file and its HDMI audio test report print it.
#ifndef DIAG_EDIDAUDIO_H
#define DIAG_EDIDAUDIO_H

#include <stdint.h>

// Writes lines of text into out (at most cap - 1 bytes, always terminated) and returns their length:
//   Monitor: <name of the display descriptor 0xFC, or "(none named)">
//   HDMI vendor block: physical address, flags, TMDS limit | not present (a DVI screen: no HDMI audio)
//   Audio: one line per short audio descriptor: <format>, <n> channels, <rates> kHz, <sample sizes> (LPCM) or max <n> kbit/s (the compressed formats)
//   Speakers: the speaker allocation block | none
//   Extension blocks: n (CEA-861: m); a line that says plainly when the screen names no audio at all
// A buffer that is no EDID (header, length) yields one line that says so.
int edid_audio_text(const uint8_t *edid, int len, char *out, int cap);

#endif
