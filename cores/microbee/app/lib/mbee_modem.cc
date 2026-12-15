#include "mbee_modem.h"
#include "mbee_regs.h"
#include "lwip/sockets.h"
#include "lwip/netif.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"
#include "netdb.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

namespace {

enum { ST_CMD = 0, ST_GOT_A, ST_LINE, ST_ONLINE, ST_DIAL };
enum { RES_OK = 0, RES_CONNECT = 1, RES_RING = 2, RES_NOCARR = 3, RES_ERROR = 4, RES_NONE = 0xFF };
enum { CONN_NONE = 0, CONN_LOOP, CONN_TCP };
enum { LINE_MAX = 40 };

const char *const res_text[] = { "OK", "CONNECT", "RING", "NO CARRIER", "ERROR" };
const uint16_t speeds[] = { 300, 600, 1200, 2400, 4800, 9600, 19200 };
const uint8_t speed_code[] = { 1, 9, 5, 10, 11, 12, 14 };            // V0 CONNECT codes per speed

// The dial runs in a task of its own (the name lookup and the connect wait); it touches no register, only this.
struct Dial {
    volatile int state;                 // 0 idle, 1 running, 2 connected (fd), 3 failed
    volatile bool abandon;              // the modem gave up waiting: the task closes what it got
    int fd;
    char host[LINE_MAX + 1];
    uint16_t port;
    // for ATI3: how the last dial went
    int why;                            // 0 connected, 1 name not found, 2 no socket, 3 connect failed
    int err;                            // errno of the connect
    uint32_t addr;                      // the address the name gave (network order)
};
Dial g_dial;

struct Modem {
    bool on;
    int state;
    int conn;
    int fd;
    bool e, q, v, k4, xoff;
    uint8_t x;
    uint8_t s[16];
    char line[LINE_MAX + 1];
    int len;
    char last[LINE_MAX + 1];
    // escape: +++ with the guard time before and after
    uint32_t last_rx_ms;
    int plus;
    uint32_t plus_ms;
    // telnet
    int iac;                            // 0 data, 1 after IAC, 2 after IAC + verb, 3 in a subnegotiation, 4 IAC in it
    uint8_t verb;
    uint8_t loop_buf[256];
    int loop_n;
};
Modem g_m;

void defaults(Modem &m)
{
    m.e = true; m.q = false; m.v = true; m.x = 4; m.k4 = false;
    memset(m.s, 0, sizeof(m.s));
    m.s[2] = '+'; m.s[3] = 13; m.s[4] = 10; m.s[5] = 8; m.s[12] = 50;
}

uint32_t guard_ms(const Modem &m) { return (uint32_t)m.s[12] * 20u; }

// ---- the core's serial end
void tx(CoreCtx *c, uint8_t b) { c->io->wr(MB_MDM_TX, b); }
int tx_free(CoreCtx *c) { return c->io->rd(MB_MDM_TXFREE) | ((c->io->rd(MB_MDM_TXFREE + 1) & 7) << 8); }
void tx_str(CoreCtx *c, const char *t) { while (*t) tx(c, (uint8_t)*t++); }
void arm(CoreCtx *c) { c->io->wr(MB_MDM_CTRL, 0x01); }
int speed_idx(CoreCtx *c) { return (c->io->rd(MB_MDM_STATUS) >> 5) & 7; }

void crlf(CoreCtx *c, const Modem &m) { tx(c, m.s[3]); tx(c, m.s[4]); }

void result(CoreCtx *c, Modem &m, int r)
{
    if (m.q || r == RES_NONE) {
        return;
    }
    int si = speed_idx(c);
    if (si > 6) si = 6;
    if (m.v) {
        crlf(c, m);
        tx_str(c, res_text[r]);
        if (r == RES_CONNECT && m.x > 0) {
            char t[12];
            snprintf(t, sizeof(t), " %u", speeds[si]);
            tx_str(c, t);
        }
        crlf(c, m);
    } else {
        char t[8];
        snprintf(t, sizeof(t), "%u", (unsigned)(r == RES_CONNECT && m.x > 0 ? speed_code[si] : r));
        tx_str(c, t);
        tx(c, m.s[3]);
    }
}

void info_line(CoreCtx *c, const Modem &m, const char *t) { crlf(c, m); tx_str(c, t); }

void hang_up(Modem &m)
{
    // only a socket this modem opened: before the first connection fd is not one (a socket 0 belongs to someone else)
    if (m.conn == CONN_TCP && m.fd >= 0) {
        lwip_close(m.fd);
    }
    m.fd = -1;
    m.conn = CONN_NONE;
    m.loop_n = 0;
    m.xoff = false;
}

void to_cmd(CoreCtx *c, Modem &m)
{
    m.state = ST_CMD;
    m.len = 0;
    arm(c);
}

void dial_task(void *)
{
    Dial &d = g_dial;
    int fd = -1;
    struct hostent he, *res = 0;
    char buf[256];
    int err = 0;
    bool ok = false;
    d.why = 1; d.err = 0; d.addr = 0;
    if (lwip_gethostbyname_r(d.host, &he, buf, sizeof(buf), &res, &err) == 0 && res && res->h_addr) {
        memcpy(&d.addr, res->h_addr, 4);
        d.why = 2;
        fd = lwip_socket(AF_INET, SOCK_STREAM, 0);
        if (fd >= 0) {
            d.why = 3;
            struct sockaddr_in a;
            memset(&a, 0, sizeof(a));
            a.sin_family = AF_INET;
            a.sin_port = htons(d.port);
            memcpy(&a.sin_addr, res->h_addr, sizeof(a.sin_addr));
            if (lwip_connect(fd, (struct sockaddr *)&a, sizeof(a)) != 0) d.err = errno;
            else {
                d.why = 0;
                int fl = lwip_fcntl(fd, F_GETFL, 0);
                lwip_fcntl(fd, F_SETFL, fl | O_NONBLOCK);
                int one = 1;
                lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
                ok = true;
            }
        }
    }
    if (!ok && fd >= 0) {
        lwip_close(fd);
        fd = -1;
    }
    if (d.abandon && fd >= 0) {
        lwip_close(fd);
        fd = -1;
        ok = false;
    }
    d.fd = fd;
    d.state = ok ? 2 : 3;
    vTaskDelete(NULL);
}

// ATD: the rest of the line is the number: T / P and spaces are skipped; LOOP or host[:port]
int dial(CoreCtx *c, Modem &m, const char *p)
{
    while (*p == ' ') p++;
    if (toupper((unsigned char)*p) == 'T' || toupper((unsigned char)*p) == 'P') p++;     // one T / P: the dial mode
    while (*p == ' ') p++;
    if (!*p) {
        return RES_ERROR;
    }
    hang_up(m);
    if (strcasecmp(p, "LOOP") == 0) {
        m.conn = CONN_LOOP;
        m.state = ST_ONLINE;
        m.plus = 0;
        return RES_CONNECT;
    }
    if (g_dial.state == 1) {
        return RES_ERROR;                   // an earlier dial is still waiting for its answer
    }
    char host[LINE_MAX + 1];
    snprintf(host, sizeof(host), "%s", p);
    char *sp = strchr(host, ' ');
    if (sp) *sp = 0;
    uint16_t port = 23;
    char *colon = strchr(host, ':');
    if (colon) {
        *colon = 0;
        port = (uint16_t)atoi(colon + 1);
        if (!port) return RES_ERROR;
    }
    if (!host[0]) {
        return RES_ERROR;
    }
    snprintf(g_dial.host, sizeof(g_dial.host), "%s", host);
    g_dial.port = port;
    g_dial.abandon = false;
    g_dial.fd = -1;
    g_dial.state = 1;
    if (xTaskCreate(dial_task, "Mbee dial", 6 * configMINIMAL_STACK_SIZE, NULL, tskIDLE_PRIORITY + 1, NULL) != pdPASS) {
        g_dial.state = 0;
        return RES_ERROR;
    }
    printf("[mbee] modem: dialling %s:%u\n", host, port);
    m.state = ST_DIAL;
    return RES_NONE;
}

int number(const char *&p)
{
    int n = 0;
    while (isdigit((unsigned char)*p)) n = n * 10 + (*p++ - '0');
    return n;
}

// The command line after AT. The result: RES_OK, RES_ERROR, RES_CONNECT (online again or the loop), RES_NONE (a dial, its result follows).
int execute(CoreCtx *c, Modem &m, const char *p)
{
    while (*p) {
        char k = (char)toupper((unsigned char)*p++);
        switch (k) {
        case ' ': break;
        case 'E': m.e = number(p) != 0; break;
        case 'Q': m.q = number(p) != 0; break;
        case 'V': m.v = number(p) != 0; break;
        case 'X': { int n = number(p); if (n > 4) return RES_ERROR; m.x = (uint8_t)n; break; }
        case 'Z': number(p); defaults(m); break;
        case 'H': number(p); hang_up(m); break;
        case 'O':
            number(p);
            if (m.conn == CONN_NONE) return RES_ERROR;
            m.state = ST_ONLINE; m.plus = 0;
            return RES_CONNECT;
        case 'I': {
            int n = number(p);
            if (n == 0) info_line(c, m, "Microbee TRX64 modem 1.0");
            else if (n == 1) info_line(c, m, "ATDT host:port (telnet, port 23 by default), ATDT LOOP, ATI3 network");
            else if (n == 3) {
                char t[80], a1[16], a2[16], a3[16];
                struct netif *nf = netif_default;
                const ip_addr_t *dns = dns_getserver(0);
                if (nf) {
                    ip4addr_ntoa_r(netif_ip4_addr(nf), a1, sizeof(a1));
                    ip4addr_ntoa_r(netif_ip4_gw(nf), a2, sizeof(a2));
                } else { strcpy(a1, "none"); strcpy(a2, "none"); }
                ipaddr_ntoa_r(dns, a3, sizeof(a3));
                snprintf(t, sizeof(t), "IP %s GW %s DNS %s", a1, a2, a3);
                info_line(c, m, t);
                if (g_dial.host[0]) {
                    ip4_addr_t ad; ad.addr = g_dial.addr;
                    ip4addr_ntoa_r(&ad, a1, sizeof(a1));
                    static const char *const why[] = { "connected", "name not found", "no socket", "no answer" };
                    snprintf(t, sizeof(t), "Last %s:%u = %s: %s", g_dial.host, g_dial.port, g_dial.addr ? a1 : "?", why[g_dial.why & 3]);
                    info_line(c, m, t);
                    if (g_dial.why == 3) { snprintf(t, sizeof(t), "errno %d", g_dial.err); info_line(c, m, t); }
                }
            }
            else if (n == 2) {
                char t[24];
                snprintf(t, sizeof(t), "Speed %u", speeds[speed_idx(c) > 6 ? 6 : speed_idx(c)]);
                info_line(c, m, t);
            } else return RES_ERROR;
            break;
        }
        case 'S': {
            int r = number(p);
            if (r >= 16) return RES_ERROR;
            if (*p == '=') { p++; int v = number(p); if (v > 255) return RES_ERROR; m.s[r] = (uint8_t)v; }
            else if (*p == '?') { p++; char t[8]; snprintf(t, sizeof(t), "%03u", m.s[r]); info_line(c, m, t); }
            else return RES_ERROR;
            break;
        }
        case 'D': return dial(c, m, p);
        case 'A': return RES_NOCARR;        // answer: nobody calls in
        case '&': {
            char f = (char)toupper((unsigned char)*p);
            if (!f) return RES_ERROR;
            p++;
            int n = number(p);
            if (f == 'F') defaults(m);
            else if (f == 'K') m.k4 = (n == 4);
            break;
        }
        case '\\': case '%':
            if (!*p) return RES_ERROR;
            p++; number(p);
            break;
        default:
            if (strchr("BCLMNPTWY", k)) { number(p); break; }
            return RES_ERROR;
        }
    }
    return RES_OK;
}

void run_line(CoreCtx *c, Modem &m, const char *cmd)
{
    int r = execute(c, m, cmd);
    if (m.state == ST_DIAL) {
        return;                             // the result comes with the connection
    }
    result(c, m, r);
    if (r == RES_CONNECT) {
        m.state = ST_ONLINE;
        m.plus = 0;
    } else {
        to_cmd(c, m);
    }
}

// ---- online: the Microbee's bytes to the line
void line_out(Modem &m, const uint8_t *b, int n)
{
    if (m.conn == CONN_LOOP) {
        for (int i = 0; i < n && m.loop_n < (int)sizeof(m.loop_buf); i++) m.loop_buf[m.loop_n++] = b[i];
        return;
    }
    if (m.conn != CONN_TCP || m.fd < 0) {
        return;
    }
    uint8_t out[128];
    int k = 0;
    for (int i = 0; i < n; i++) {
        out[k++] = b[i];
        if (b[i] == 0xFF) out[k++] = 0xFF;      // telnet: IAC is doubled
        if (k >= (int)sizeof(out) - 1) { lwip_send(m.fd, out, k, 0); k = 0; }
    }
    if (k) lwip_send(m.fd, out, k, 0);
}

// telnet: the commands in the data from the line are answered (refuse everything but the server's echo and go-ahead suppression) and taken out
void telnet_reply(Modem &m, uint8_t verb, uint8_t opt)
{
    uint8_t r[3] = { 0xFF, 0, opt };
    if (verb == 251) r[1] = (opt == 1 || opt == 3) ? 253 : 254;      // WILL -> DO (echo, SGA) / DONT
    else if (verb == 253) r[1] = (opt == 3) ? 251 : 252;              // DO -> WILL (SGA) / WONT
    else return;                                                       // WONT / DONT: nothing
    lwip_send(m.fd, r, 3, 0);
}

int telnet_filter(Modem &m, uint8_t *b, int n)
{
    int k = 0;
    for (int i = 0; i < n; i++) {
        uint8_t x = b[i];
        switch (m.iac) {
        case 0: if (x == 0xFF) m.iac = 1; else b[k++] = x; break;
        case 1:
            if (x == 0xFF) { b[k++] = x; m.iac = 0; }
            else if (x >= 251 && x <= 254) { m.verb = x; m.iac = 2; }
            else if (x == 250) m.iac = 3;
            else m.iac = 0;
            break;
        case 2: telnet_reply(m, m.verb, x); m.iac = 0; break;
        case 3: if (x == 0xFF) m.iac = 4; break;
        case 4: m.iac = (x == 240) ? 0 : 3; break;
        }
    }
    return k;
}

void carrier_lost(CoreCtx *c, Modem &m)
{
    hang_up(m);
    result(c, m, RES_NOCARR);
    to_cmd(c, m);
}

// the line's bytes to the Microbee, as many as its FIFO takes
void line_in(CoreCtx *c, Modem &m)
{
    if (m.xoff) return;
    int room = tx_free(c);
    if (m.k4) {
        // XON/XOFF: at most 16 bytes wait in the FIFO, so that an XOFF stops the data at once (Telcom asks 100 bytes before its queue is full)
        int queued = 1023 - room;
        room = queued >= 16 ? 0 : 16 - queued;
    }
    if (room <= 0) return;
    if (m.conn == CONN_LOOP) {
        int n = m.loop_n < room ? m.loop_n : room;
        for (int i = 0; i < n; i++) tx(c, m.loop_buf[i]);
        memmove(m.loop_buf, m.loop_buf + n, m.loop_n - n);
        m.loop_n -= n;
        return;
    }
    if (m.conn != CONN_TCP || m.fd < 0) return;
    uint8_t buf[256];
    int want = room < (int)sizeof(buf) ? room : (int)sizeof(buf);
    int n = lwip_recv(m.fd, buf, want, 0);
    if (n == 0) {
        if (m.state == ST_ONLINE) carrier_lost(c, m);
        else hang_up(m);                    // gone while in command mode: ATO finds no line
        return;
    }
    if (n < 0) {
        if (errno != EWOULDBLOCK && errno != EAGAIN) {
            if (m.state == ST_ONLINE) carrier_lost(c, m);
            else hang_up(m);
        }
        return;
    }
    n = telnet_filter(m, buf, n);
    if (m.state == ST_ONLINE) {
        for (int i = 0; i < n; i++) tx(c, buf[i]);
    }
}

// one byte the Microbee sent
void rx_byte(CoreCtx *c, Modem &m, uint8_t b, uint32_t now)
{
    switch (m.state) {
    case ST_CMD:                            // the hardware passes only "A" / "a" while it is armed
        if ((b & 0x5F) == 'A') {
            if (m.e) tx(c, b);
            m.state = ST_GOT_A;
        } else arm(c);
        break;
    case ST_GOT_A:
        if ((b & 0x5F) == 'T') {
            if (m.e) tx(c, b);
            m.state = ST_LINE;
            m.len = 0;
        } else if (b == '/') {
            if (m.e) tx(c, b);
            run_line(c, m, m.last);
        } else to_cmd(c, m);
        break;
    case ST_LINE:
        if (b == m.s[3]) {
            if (m.e) tx(c, b);
            m.line[m.len] = 0;
            snprintf(m.last, sizeof(m.last), "%s", m.line);
            run_line(c, m, m.line);
        } else if (b == m.s[5] || b == 127) {
            if (m.len > 0) {
                m.len--;
                if (m.e) { tx(c, m.s[5]); tx(c, ' '); tx(c, m.s[5]); }
            }
        } else if (b >= 32 && m.len < LINE_MAX) {
            m.line[m.len++] = (char)b;
            if (m.e) tx(c, b);
        }
        break;
    case ST_DIAL:                           // a key gives up the dial
        g_dial.abandon = true;
        result(c, m, RES_NOCARR);
        to_cmd(c, m);
        break;
    case ST_ONLINE: {
        if (m.k4 && (b == 0x13 || b == 0x11)) { m.xoff = (b == 0x13); break; }
        // +++: guard time before the first, each within the guard time, then the guard time with nothing
        if (b == m.s[2] && m.s[2] < 128) {
            if (m.plus == 0 && now - m.last_rx_ms < guard_ms(m)) m.plus = 0;
            else if (m.plus < 3) { m.plus++; m.plus_ms = now; }
        } else m.plus = 0;
        line_out(m, &b, 1);
        break;
    }
    }
    m.last_rx_ms = now;
}

}  // namespace

void mbm_enable(CoreCtx *c, bool on)
{
    Modem &m = g_m;
    if (on == m.on) return;
    if (m.on) {
        hang_up(m);
        if (g_dial.state == 1) g_dial.abandon = true;
    }
    memset(&m, 0, sizeof(m));
    m.fd = -1;
    defaults(m);
    m.on = on;
    if (on) {
        c->io->wr(MB_MDM_CTRL, 0x0F);       // arm, clear both FIFOs and the overflow
        to_cmd(c, m);
    }
}

void mbm_poll(CoreCtx *c)
{
    Modem &m = g_m;
    if (!m.on) return;
    uint32_t now = c->io->now_ms();
    // a dial that ended
    if (m.state == ST_DIAL && g_dial.state >= 2) {
        if (g_dial.state == 2) {
            m.fd = g_dial.fd;
            m.conn = CONN_TCP;
            m.iac = 0;
            m.state = ST_ONLINE;
            m.plus = 0;
            result(c, m, RES_CONNECT);
        } else {
            result(c, m, RES_NOCARR);
            to_cmd(c, m);
        }
        g_dial.state = 0;
    } else if (m.state != ST_DIAL && g_dial.state >= 2) {
        if (g_dial.state == 2 && g_dial.fd >= 0) lwip_close(g_dial.fd);   // a dial given up that connected after all
        g_dial.state = 0;
    }
    // the Microbee's bytes
    for (int i = 0; i < 64 && (c->io->rd(MB_MDM_STATUS) & 1); i++) {
        uint8_t b = c->io->rd(MB_MDM_RX);
        c->io->wr(MB_MDM_RX, 0);
        rx_byte(c, m, b, now);
    }
    // the escape: three escape characters and then the guard time without anything
    if (m.state == ST_ONLINE && m.plus == 3 && now - m.plus_ms >= guard_ms(m) && now - m.last_rx_ms >= guard_ms(m)) {
        m.plus = 0;
        result(c, m, RES_OK);
        to_cmd(c, m);
    }
    // the line's bytes
    if (m.state == ST_ONLINE && m.conn != CONN_NONE) line_in(c, m);
}
