// T275 S2: the audio part of an EDID as text (cores/diag/app/lib/edidaudio.cc). Two EDIDs built byte by byte from the CTA-861 layouts (the names, the data block headers, the short audio descriptor
// bytes, the speaker allocation and the HDMI vendor block as they stand in a television's EDID): a television with LPCM and AC-3 and a speaker block, and a DVI monitor without any of it. They are
// constructions, not dumps of a screen: the file the board writes (S1) gives the first real ones.
#include "check.h"
#include "edidaudio.h"
#include <string.h>
#include <string>
#include <vector>

static uint8_t sumfix(uint8_t *b)
{
    int s = 0;
    for (int i = 0; i < 127; i++) s += b[i];
    return (uint8_t)(256 - (s & 255));
}

static std::vector<uint8_t> build(const char *name, const std::vector<uint8_t> *cea_data)
{
    std::vector<uint8_t> e(cea_data ? 256 : 128, 0);
    static const uint8_t hdr[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    memcpy(&e[0], hdr, 8);
    e[126] = cea_data ? 1 : 0;
    uint8_t *d = &e[54 + 18];                       // the second descriptor: the monitor name
    d[3] = 0xFC;
    memset(d + 5, ' ', 13);
    memcpy(d + 5, name, strlen(name));
    d[5 + strlen(name)] = 0x0A;
    e[127] = sumfix(&e[0]);
    if (cea_data) {
        uint8_t *c = &e[128];
        c[0] = 0x02; c[1] = 0x03;
        c[2] = (uint8_t)(4 + cea_data->size());
        c[3] = 0x20;
        memcpy(c + 4, cea_data->data(), cea_data->size());
        c[127] = sumfix(c);
    }
    return e;
}

int main()
{
    char out[1500];
    {   // a television: LPCM 2 channels 32 / 44.1 / 48 kHz 16 / 20 / 24 bit, AC-3 6 channels 32-48 kHz 640 kbit/s, front left / right, HDMI vendor block 1.0.0.0, AI, TMDS 225 MHz
        std::vector<uint8_t> cea;
        cea.push_back((1 << 5) | 6); cea.insert(cea.end(), { 0x09, 0x07, 0x07, 0x15, 0x07, 0x50 });
        cea.push_back((4 << 5) | 3); cea.insert(cea.end(), { 0x01, 0x00, 0x00 });
        cea.push_back((3 << 5) | 7); cea.insert(cea.end(), { 0x03, 0x0C, 0x00, 0x10, 0x00, 0x80, 0x2D });
        std::vector<uint8_t> e = build("SONY TV  *00", &cea);
        int n = edid_audio_text(e.data(), (int)e.size(), out, sizeof(out));
        CHECK_EQ(n, (int)strlen(out));
        std::string t = out;
        CHECK(t.find("Monitor: SONY TV  *00") != std::string::npos);
        CHECK(t.find("Audio: LPCM, 2 channels, 32 44.1 48 kHz, sample sizes 16 20 24 bit") != std::string::npos);
        CHECK(t.find("Audio: AC-3, 6 channels, 32 44.1 48 kHz, max 640 kbit/s") != std::string::npos);
        CHECK(t.find("Speakers: front left/right\n") != std::string::npos);
        CHECK(t.find("HDMI vendor block: physical address 1.0.0.0, supports AI, TMDS limit 225 MHz") != std::string::npos);
        CHECK(t.find("Extension blocks: 1 (CEA-861: 1)") != std::string::npos);
        CHECK(t.find("no short audio descriptor") == std::string::npos);
    }
    for (int v = 0; v < 2; v++) {   // HDMI vendor block byte 5: b7 AI, b4 DC_30bit, b3 DC_Y444 (HDMI 1.3a Table 8-6): 0x10 names 30 bit colour only, 0x08 names 4:4:4 deep colour only
        std::vector<uint8_t> cea;
        cea.push_back((1 << 5) | 6); cea.insert(cea.end(), { 0x09, 0x07, 0x07, 0x15, 0x07, 0x50 });
        cea.push_back((3 << 5) | 6); cea.insert(cea.end(), { 0x03, 0x0C, 0x00, 0x10, 0x00, (uint8_t)(v ? 0x08 : 0x10) });
        std::vector<uint8_t> e = build("DC TV", &cea);
        edid_audio_text(e.data(), (int)e.size(), out, sizeof(out));
        std::string t = out;
        CHECK((t.find(", 30 bit colour") != std::string::npos) == (v == 0));
        CHECK((t.find("YCbCr 4:4:4 deep colour") != std::string::npos) == (v == 1));
    }
    {   // a DVI monitor: no extension, no audio, no HDMI block
        std::vector<uint8_t> e = build("DVI MON", 0);
        edid_audio_text(e.data(), (int)e.size(), out, sizeof(out));
        std::string t = out;
        CHECK(t.find("Monitor: DVI MON") != std::string::npos);
        CHECK(t.find("HDMI vendor block: not present") != std::string::npos);
        CHECK(t.find("declares no audio") != std::string::npos);
        CHECK(t.find("Speakers: no speaker allocation block") != std::string::npos);
        CHECK(t.find("Extension blocks: 0 (CEA-861: 0)") != std::string::npos);
    }
    {   // a CEA extension that names no audio but is HDMI, and a data block that runs past the collection; a short buffer; a buffer that is no EDID; a small output buffer
        std::vector<uint8_t> cea = { (3 << 5) | 5, 0x03, 0x0C, 0x00, 0x21, 0x00 };
        std::vector<uint8_t> e = build("X", &cea);
        edid_audio_text(e.data(), (int)e.size(), out, sizeof(out));
        CHECK(strstr(out, "HDMI vendor block: physical address 2.1.0.0") != 0);
        CHECK(strstr(out, "declares no audio") != 0);
        std::vector<uint8_t> bad = { (1 << 5) | 30, 0x09, 0x07, 0x07 };
        e = build("X", &bad);
        edid_audio_text(e.data(), (int)e.size(), out, sizeof(out));
        CHECK(strstr(out, "runs past the block collection") != 0);
        edid_audio_text(e.data(), 100, out, sizeof(out));
        CHECK(strstr(out, "No EDID") != 0);
        uint8_t junk[128] = { 1 };
        edid_audio_text(junk, 128, out, sizeof(out));
        CHECK(strstr(out, "No EDID") != 0);
        char tiny[20];
        std::vector<uint8_t> t2 = build("LONGNAME", 0);
        int n = edid_audio_text(t2.data(), (int)t2.size(), tiny, sizeof(tiny));
        CHECK(n < (int)sizeof(tiny));
        CHECK_EQ(n, (int)strlen(tiny));
    }
    DONE("test_edidaudio");
}
