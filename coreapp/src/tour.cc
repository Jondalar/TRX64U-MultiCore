// The player's pure parts (tour.h, T299).
#include "tour.h"
#include "tour_log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const TYPE_NAME[TT_N] = { "info", "picture", "folders", "roms", "tour", "mark", "do" };

const char *tour_type_name(int t) { return t >= 0 && t < TT_N ? TYPE_NAME[t] : ""; }
bool tour_is_coach(int t) { return t == TT_MARK || t == TT_DO; }

// ---- the reader (T294's subset of TOML, wizard.cc until T299) ----------------------------------------------------------------------------------------------
namespace {

struct Reader {
    const char *p, *end;
    int line;
    char *why;
    int whylen;
    TourFlow *out;
    bool fail(const char *what)
    {
        snprintf(why, whylen, "line %d: %s", line, what);
        return false;
    }
};

const char *skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) {
        p++;
    }
    return p;
}

// After a value: only spaces and a comment may follow on the line.
bool rest_empty(const char *p, const char *end)
{
    p = skip_ws(p, end);
    return p >= end || *p == '\n' || *p == '#';
}

// A basic string at *pp (on its opening quote) into buf; *pp after the closing quote.
bool read_string(Reader &r, const char **pp, char *buf, int cap)
{
    const char *p = *pp + 1;
    int n = 0;
    while (p < r.end && *p != '"' && *p != '\n') {
        char c = *p++;
        if (c == '\\' && p < r.end) {
            char e = *p++;
            c = e == 'n' ? '\n' : e == 't' ? '\t' : e == '"' ? '"' : e == '\\' ? '\\' : 0;
            if (!c) {
                return r.fail("an escape the reader does not take");
            }
        }
        if (n >= cap - 1) {
            return r.fail("a string longer than a line of the page");
        }
        buf[n++] = c;
    }
    if (p >= r.end || *p != '"') {
        return r.fail("a string without its closing quote");
    }
    buf[n] = 0;
    *pp = p + 1;
    return true;
}

const char *keep(Reader &r, const char *s, int l)
{
    if (r.out->used + l + 1 > TOUR_POOL) {
        return 0;
    }
    char *d = r.out->pool + r.out->used;
    memcpy(d, s, (size_t)l);
    d[l] = 0;
    r.out->used += l + 1;
    return d;
}

// The value of a key: a string, an array of strings (over several lines), or a bare word (kept as text). `lines`: how many strings an array held.
bool read_value(Reader &r, const char **pp, char *buf, int cap, int *lines)
{
    const char *p = skip_ws(*pp, r.end);
    *lines = 0;
    buf[0] = 0;
    if (p < r.end && *p == '"') {
        if (!read_string(r, &p, buf, cap)) {
            return false;
        }
        *lines = 1;
    } else if (p < r.end && *p == '[') {
        p++;
        int n = 0;
        for (;;) {
            p = skip_ws(p, r.end);
            if (p < r.end && *p == '#') {
                while (p < r.end && *p != '\n') {
                    p++;
                }
            }
            if (p < r.end && *p == '\n') {
                p++;
                r.line++;
                continue;
            }
            if (p >= r.end) {
                return r.fail("an array without its closing bracket");
            }
            if (*p == ']') {
                p++;
                break;
            }
            if (*p != '"') {
                return r.fail("an array holds strings only");
            }
            char s[TOUR_LINE + 1];
            if (!read_string(r, &p, s, sizeof(s))) {
                return false;
            }
            if (++*lines > TOUR_LINES) {
                return r.fail("more lines than a page holds");
            }
            int l = (int)strlen(s);
            if (n + (n ? 1 : 0) + l >= cap) {
                return r.fail("more text than a page holds");
            }
            if (*lines > 1) {
                buf[n++] = '\n';
            }
            memcpy(buf + n, s, (size_t)l + 1);
            n += l;
            p = skip_ws(p, r.end);
            if (p < r.end && *p == ',') {
                p++;
            }
        }
    } else {
        int n = 0;
        while (p < r.end && *p != '\n' && *p != '#' && *p != ' ' && *p != '\t' && *p != '\r' && n < cap - 1) {
            buf[n++] = *p++;
        }
        buf[n] = 0;
        if (!n) {
            return r.fail("a key without a value");
        }
    }
    if (!rest_empty(p, r.end)) {
        return r.fail("something after the value");
    }
    *pp = p;
    return true;
}

// T294 review S5: a value as the page shows it: at most TOUR_LINES lines of at most TOUR_LINE characters each.
bool fits_page(const char *v)
{
    int lines = 1, col = 0;
    for (; *v; v++) {
        if (*v == '\n') {
            lines++;
            col = 0;
        } else if (++col > TOUR_LINE) {
            return false;
        }
    }
    return lines <= TOUR_LINES;
}

void warn(TourFlow *f, int line, const char *fmt, const char *a, const char *b)
{
    if (f->nwarn >= TOUR_WARNS) {
        return;
    }
    TourWarn &w = f->warn[f->nwarn++];
    w.line = (uint16_t)line;
    snprintf(w.why, sizeof(w.why), fmt, a, b);
}

// The strings of an array value, one name each (split at '\n'), into dst; the names the app refuses are dropped with a warning (S13).
bool take_names(Reader &r, const char *val, const char **dst, uint8_t *n, const TourApp &app, const char *key)
{
    *n = 0;
    for (const char *p = val; *p;) {
        const char *e = strchr(p, '\n');
        int l = e ? (int)(e - p) : (int)strlen(p);
        char nm[48];
        if (l >= (int)sizeof(nm)) {
            char m[80];
            snprintf(m, sizeof(m), "%s: a name of %d characters is longer than %d", key, l, (int)sizeof(nm) - 1);
            warn(r.out, r.line, "%s%s", m, "");                 // S13: told, never dropped silently
        } else if (l > 0) {
            memcpy(nm, p, (size_t)l);
            nm[l] = 0;
            char why[48] = "not known here";
            if (app.intent && !app.intent(nm, why, sizeof(why))) {
                char m[80];
                snprintf(m, sizeof(m), "%s \"%s\"", key, nm);
                warn(r.out, r.line, "%s %s", m, why);
            } else if (*n < TOUR_NAMES) {
                if (!(dst[*n] = keep(r, nm, l))) {
                    return r.fail("the file holds more text than the app keeps");
                }
                (*n)++;
            } else {
                char m[80];
                snprintf(m, sizeof(m), "%s \"%s\": more than %d names", key, nm, TOUR_NAMES);
                warn(r.out, r.line, "%s%s", m, "");
            }
        }
        p = e ? e + 1 : p + l;
    }
    return true;
}

}  // namespace

bool tour_parse(const char *text, int len, const TourApp &app, TourFlow *out, char *why, int whylen)
{
    memset(out, 0, sizeof(*out));
    why[0] = 0;
    out->occ = TO_DEFAULT;
    out->title = "";
    if (len >= 3 && (uint8_t)text[0] == 0xEF && (uint8_t)text[1] == 0xBB && (uint8_t)text[2] == 0xBF) {
        text += 3;                                              // a UTF-8 byte order mark (an editor's): not part of the first line
        len -= 3;
    }
    Reader r = { text, text + len, 1, why, whylen, out };
    TourStep *cur = 0;
    char *val = (char *)malloc(TOUR_LINES * (TOUR_LINE + 1) + 1);   // only for the call
    if (!val) {
        snprintf(why, whylen, "no memory to read it");
        return false;
    }
    const int vcap = TOUR_LINES * (TOUR_LINE + 1) + 1;
    bool ok = true;
    const char *p = text;
    while (ok && p < r.end) {
        p = skip_ws(p, r.end);
        if (p < r.end && *p == '\n') {
            p++;
            r.line++;
            continue;
        }
        if (p >= r.end) {
            break;
        }
        if (*p == '#') {
            while (p < r.end && *p != '\n') {
                p++;
            }
            continue;
        }
        if (*p == '[') {
            if (r.end - p >= 8 && !strncmp(p, "[[step]]", 8) && rest_empty(p + 8, r.end)) {
                if (out->n >= TOUR_STEPS) {
                    char m[40];
                    snprintf(m, sizeof(m), "more than %d steps", TOUR_STEPS);
                    ok = r.fail(m);
                    break;
                }
                cur = &out->step[out->n++];
                cur->type = 0xFF;
                cur->line = (uint16_t)r.line;
                cur->title = cur->text = cur->rows = cur->setting = cur->value = cur->yes = cur->no = cur->tour = cur->anchor = cur->go = cur->hint = "";
                while (p < r.end && *p != '\n') {
                    p++;
                }
                continue;
            }
            ok = r.fail("a table other than [[step]]");
            break;
        }
        char key[32];
        int k = 0;
        while (p < r.end && (((*p | 0x20) >= 'a' && (*p | 0x20) <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-') && k < (int)sizeof(key) - 1) {
            key[k++] = *p++;
        }
        key[k] = 0;
        p = skip_ws(p, r.end);
        if (!k || p >= r.end || *p != '=') {
            ok = r.fail("not a key = value line");
            break;
        }
        p++;
        int lines = 0;
        const int kline = r.line;
        if (!read_value(r, &p, val, vcap, &lines)) {
            ok = false;
            break;
        }
        const int vline = r.line;
        r.line = kline;                                         // a message names the line of the key
        if (!cur) {
            // the keys of the file (before its first step): its occasions (P1) and a tour's title (P12); others are skipped
            if (!strcmp(key, "occasion")) {
                out->occ = 0;
                for (const char *q = val; *q;) {
                    const char *e = strchr(q, '\n');
                    int l = e ? (int)(e - q) : (int)strlen(q);
                    int bit = l == 3 && !strncmp(q, "new", 3) ? TO_NEW : l == 6 && !strncmp(q, "update", 6) ? TO_UPDATE : l == 4 && !strncmp(q, "hand", 4) ? TO_HAND : 0;
                    if (!bit) {
                        ok = r.fail("an occasion other than new, update, hand");
                        break;
                    }
                    out->occ |= (uint8_t)bit;
                    q = e ? e + 1 : q + l;
                }
                if (ok && !out->occ) {
                    ok = r.fail("an occasion other than new, update, hand");
                }
            } else if (!strcmp(key, "title")) {
                if (lines != 1 || strlen(val) > TOUR_LINE || strchr(val, '\n')) {
                    ok = r.fail("this key takes one string of one line");
                } else if (!(out->title = keep(r, val, (int)strlen(val)))) {
                    ok = r.fail("the file holds more text than the app keeps");
                }
            }
            r.line = vline;
            continue;
        }
        const char **dst = !strcmp(key, "title") ? &cur->title : !strcmp(key, "text") ? &cur->text : !strcmp(key, "rows") ? &cur->rows
                         : !strcmp(key, "setting") ? &cur->setting : !strcmp(key, "value") ? &cur->value : !strcmp(key, "yes") ? &cur->yes
                         : !strcmp(key, "no") ? &cur->no : !strcmp(key, "tour") ? &cur->tour : !strcmp(key, "anchor") ? &cur->anchor
                         : !strcmp(key, "goto") ? &cur->go : !strcmp(key, "hint") ? &cur->hint : 0;
        if (!strcmp(key, "type")) {
            if (cur->type != 0xFF) {
                ok = r.fail("a second type in this step");
            } else {
                for (int t = 0; t < TT_N; t++) {
                    if (!strcmp(val, TYPE_NAME[t]) && (app.types & TT_BIT(t))) {
                        cur->type = (uint8_t)t;
                    }
                }
                if (cur->type == 0xFF) {
                    char m[120];
                    snprintf(m, sizeof(m), "type \"%s\" is not a step here (%s)", val, app.types_text ? app.types_text : "");
                    ok = r.fail(m);
                }
            }
        } else if (!strcmp(key, "wait") || !strcmp(key, "allow")) {
            const bool w = key[0] == 'w';
            ok = take_names(r, val, w ? cur->wait : cur->allow, w ? &cur->nwait : &cur->nallow, app, key);
        } else if (dst) {
            const bool multi = dst == &cur->text || dst == &cur->rows;
            char wy[48] = "not known here";
            if (!multi && (lines != 1 || strlen(val) > TOUR_LINE || strchr(val, '\n'))) {
                ok = r.fail("this key takes one string of one line");
            } else if (multi && !fits_page(val)) {
                char m[80];
                snprintf(m, sizeof(m), "more text than a page holds (%d lines of %d characters)", TOUR_LINES, TOUR_LINE);
                ok = r.fail(m);
            } else if (dst == &cur->anchor) {
                // S13: an anchor of a kind the grammar does not have, or a name the app does not know: the step runs without it
                char kind[16];
                const char *nm = "";
                if (!tour_anchor_split(val, kind, sizeof(kind), &nm)) {
                    warn(out, r.line, "anchor \"%s\" %s", val, "has no kind the player knows");
                } else if (app.anchor && !app.anchor(kind, nm, wy, sizeof(wy))) {
                    warn(out, r.line, "anchor \"%s\" %s", val, wy);
                } else if (!(cur->anchor = keep(r, val, (int)strlen(val)))) {
                    ok = r.fail("the file holds more text than the app keeps");
                }
            } else if (dst == &cur->go && app.go && !app.go(val, wy, sizeof(wy))) {
                warn(out, r.line, "goto \"%s\" %s", val, wy);
            } else if (!(*dst = keep(r, val, (int)strlen(val)))) {
                ok = r.fail("the file holds more text than the app keeps");
            }
        }
        r.line = vline;
    }
    free(val);
    for (int i = 0; ok && i < out->n; i++) {
        TourStep &s = out->step[i];
        char m[80];
        if (s.type == 0xFF) {
            snprintf(m, sizeof(m), "step %d has no type", i + 1);
        } else if (!s.title[0] && !out->title[0]) {
            snprintf(m, sizeof(m), "step %d has no title", i + 1);
        } else if (s.type == TT_PICTURE && (!s.setting[0] || !s.value[0] || !s.yes[0] || !s.no[0])) {
            snprintf(m, sizeof(m), "the picture step needs setting, value, yes and no");
        } else if (s.type == TT_FOLDERS && (!s.yes[0] || !s.no[0])) {
            snprintf(m, sizeof(m), "the folders step needs yes and no");
        } else if (s.type == TT_TOUR && (!s.tour[0] || strlen(s.tour) >= TOUR_NAME_MAX || strpbrk(s.tour, "/\\.: "))) {
            snprintf(m, sizeof(m), "step %d: a tour step needs tour, a name of a file in tours/", i + 1);
        } else {
            if (!s.title[0]) {
                s.title = out->title;                           // a step of a tour file takes the tour's title
            }
            if (s.type == TT_DO && !s.nwait) {
                s.type = TT_MARK;                               // S13: a do step left without a name it waits for: a plain panel, RETURN goes on
            }
            continue;
        }
        snprintf(why, whylen, "%s", m);
        ok = false;
    }
    if (ok && !out->n) {
        snprintf(why, whylen, "no [[step]]");
        ok = false;
    }
    if (!ok) {
        memset(out, 0, sizeof(*out));
        out->title = "";
    }
    return ok;
}

int tour_read(int (*load)(void *ctx, const char *name, char *buf, int cap), void *ctx, const char *name, const TourApp &app, TourFlow *out, char *why,
              int whylen)
{
    memset(out, 0, sizeof(*out));
    out->title = "";
    why[0] = 0;
    if (!load) {
        return TFR_NONE;
    }
    char *text = (char *)malloc(TOUR_FILE_MAX + 1);             // one byte more than a file may have: a longer file shows as longer, not as cut
    if (!text) {
        snprintf(why, whylen, "no memory to read it");
        return TFR_NOMEM;
    }
    int n = load(ctx, name, text, TOUR_FILE_MAX + 1);
    int r = TFR_NONE;
    if (n < -1) {
        snprintf(why, whylen, "cannot be read");
        r = TFR_BROKEN;
    } else if (n > TOUR_FILE_MAX) {
        snprintf(why, whylen, "longer than %d bytes", TOUR_FILE_MAX);
        r = TFR_BROKEN;
    } else if (n >= 0) {
        r = tour_parse(text, n, app, out, why, whylen) ? TFR_FILE : TFR_BROKEN;
    }
    free(text);
    return r;
}

// ---- the anchors -------------------------------------------------------------------------------------------------------------------------------------------
static const char *const KINDS[] = { "nav", "key", "row", "part", "item", "status", "title", "tab" };

bool tour_anchor_kind(const char *kind)
{
    for (unsigned i = 0; i < sizeof(KINDS) / sizeof(KINDS[0]); i++) {
        if (!strcmp(kind, KINDS[i])) {
            return true;
        }
    }
    return false;
}

bool tour_anchor_split(const char *anchor, char *kind, int kcap, const char **name)
{
    const char *c = strchr(anchor, ':');
    int l = c ? (int)(c - anchor) : (int)strlen(anchor);
    *name = c ? c + 1 : "";
    if (l <= 0 || l >= kcap) {
        return false;
    }
    memcpy(kind, anchor, (size_t)l);
    kind[l] = 0;
    return tour_anchor_kind(kind) && (!c || **name);
}

// ---- a key in a coach step ---------------------------------------------------------------------------------------------------------------------------------
static bool in_list(const char *const *l, int n, const char *s)
{
    for (int i = 0; s && s[0] && i < n; i++) {
        if (!strcmp(l[i], s)) {
            return true;
        }
    }
    return false;
}

bool tour_waits_for(const TourStep &s, const char *intent) { return s.type == TT_DO && in_list(s.wait, s.nwait, intent); }

int tour_coach_key(const TourStep &s, int wiz, const char *view)
{
    if (wiz == TC_NEXT || wiz == TC_BACK || wiz == TC_END) {
        return wiz;                                             // D6: RETURN next (never the view's RETURN), LEFT back, ESC ends - on every page
    }
    if (tour_waits_for(s, view)) {
        return TC_WAIT;
    }
    if (in_list(s.allow, s.nallow, view)) {
        return TC_PASS;
    }
    return TC_HINT;
}

bool tour_waited(const TourStep &s, const char *intent, bool done) { return done && tour_waits_for(s, intent); }

// ---- where the mark and the panel go -----------------------------------------------------------------------------------------------------------------------
bool trect_meets(const TRect &a, const TRect &b)
{
    return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0 && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static TRect clip(const TRect &r, const TRect &c)
{
    int x0 = r.x > c.x ? r.x : c.x, y0 = r.y > c.y ? r.y : c.y;
    int x1 = r.x + r.w < c.x + c.w ? r.x + r.w : c.x + c.w, y1 = r.y + r.h < c.y + c.h ? r.y + r.h : c.y + c.h;
    TRect o = { x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0 };
    return o;
}

// The panel moved inside the content area (cut inside it: it keeps its size while it fits)
static TRect inside(TRect p, const TRect &c)
{
    if (p.w > c.w) {
        p.w = c.w;
    }
    if (p.h > c.h) {
        p.h = c.h;
    }
    if (p.x < c.x) {
        p.x = c.x;
    }
    if (p.y < c.y) {
        p.y = c.y;
    }
    if (p.x + p.w > c.x + c.w) {
        p.x = c.x + c.w - p.w;
    }
    if (p.y + p.h > c.y + c.h) {
        p.y = c.y + c.h - p.h;
    }
    return p;
}

// A label of the marked element itself: its middle lies inside the mark (a neighbour row that only touches the grown mark is not one)
static bool own_label(const TRect &l, const TRect &m)
{
    const int x = l.x + l.w / 2, y = l.y + l.h / 2;
    return m.w > 0 && x >= m.x && x < m.x + m.w && y >= m.y && y < m.y + m.h;
}

// The label area the panel covers: each label grown by TOUR_LABEL_PAD (a panel that touches text covers it); the marked element's own labels lie under the
// mark and never count
static int cover_of(const TRect &p, const TRect &m, const TRect *labels, int n)
{
    int a = 0;
    for (int i = 0; i < n; i++) {
        if (own_label(labels[i], m)) {
            continue;
        }
        const TRect g = { labels[i].x - TOUR_LABEL_PAD, labels[i].y - TOUR_LABEL_PAD, labels[i].w + 2 * TOUR_LABEL_PAD, labels[i].h + 2 * TOUR_LABEL_PAD };
        const int x0 = p.x > g.x ? p.x : g.x, x1 = p.x + p.w < g.x + g.w ? p.x + p.w : g.x + g.w;
        const int y0 = p.y > g.y ? p.y : g.y, y1 = p.y + p.h < g.y + g.h ? p.y + p.h : g.y + g.h;
        if (x1 > x0 && y1 > y0) {
            a += (x1 - x0) * (y1 - y0);
        }
    }
    return a;
}

// The largest gap between the intervals [lo[i], hi[i]) inside [from, to): its start in *at, its length the result (sorted in place, at most n)
static int largest_gap(int *lo, int *hi, int n, int from, int to, int *at)
{
    for (int i = 1; i < n; i++) {                               // insertion sort by start: a page has a few dozen labels
        const int l = lo[i], h = hi[i];
        int j = i - 1;
        for (; j >= 0 && lo[j] > l; j--) {
            lo[j + 1] = lo[j];
            hi[j + 1] = hi[j];
        }
        lo[j + 1] = l;
        hi[j + 1] = h;
    }
    int best = 0, pos = from;
    *at = from;
    for (int i = 0; i <= n; i++) {
        const int end = i < n ? (lo[i] < to ? lo[i] : to) : to;
        if (end - pos > best) {
            best = end - pos;
            *at = pos;
        }
        if (i < n && hi[i] > pos) {
            pos = hi[i];
        }
    }
    return best;
}

static void place(const TRect &elem, bool found, const TRect &markarea, const TRect &content, const TRect *avoid, int navoid, const TRect *labels, int nlabels,
                  int pw, int ph, TourPlace *out)
{
    memset(out, 0, sizeof(*out));
    out->side = -1;
    // the panel keeps TOUR_INSET inside the content area: never flush on the rail, the strip or the key bar
    const TRect in = { content.x + TOUR_INSET, content.y + TOUR_INSET, content.w - 2 * TOUR_INSET, content.h - 2 * TOUR_INSET };
    TRect centred = inside({ in.x + (in.w - pw) / 2, in.y + (in.h - ph) / 2, pw, ph }, in);
    if (found) {
        TRect g = { elem.x - TOUR_MARK_GROW, elem.y - TOUR_MARK_GROW, elem.w + 2 * TOUR_MARK_GROW, elem.h + 2 * TOUR_MARK_GROW };
        out->mark = clip(g, markarea);
    }
    if (!found || !out->mark.w) {
        out->panel = centred;
        out->cover = cover_of(centred, out->mark, labels, nlabels);
        return;
    }
    const TRect &m = out->mark;
    // the free part of the content: between the bands to avoid that cross it (the status line under the list, a strip above it)
    int ytop = in.y, ybot = in.y + in.h;
    for (int a = 0; a < navoid; a++) {
        const TRect &v = avoid[a];
        if (v.x >= in.x + in.w || v.x + v.w <= in.x || v.y >= in.y + in.h || v.y + v.h <= in.y) {
            continue;
        }
        if (v.y + v.h / 2 >= in.y + in.h / 2) {
            ybot = v.y - TOUR_GAP < ybot ? v.y - TOUR_GAP : ybot;
        } else {
            ytop = v.y + v.h + TOUR_GAP > ytop ? v.y + v.h + TOUR_GAP : ytop;
        }
    }
    const TRect fr = ybot - ytop >= ph ? TRect{ in.x, ytop, in.w, ybot - ytop } : in;
    auto valid = [&](const TRect &p) {
        if (trect_meets(p, m)) {
            return false;
        }
        for (int a = 0; a < navoid; a++) {
            if (trect_meets(p, avoid[a])) {
                return false;
            }
        }
        return true;
    };
    // 1. beside the mark (below, right, above, left), only where it covers no label: then the connector can join them
    const int cx = m.x + m.w / 2 - pw / 2, cy = m.y + m.h / 2 - ph / 2;
    const TRect side[4] = {
        { cx, m.y + m.h + TOUR_GAP, pw, ph },                   // below
        { m.x + m.w + TOUR_GAP, cy, pw, ph },                   // right
        { cx, m.y - TOUR_GAP - ph, pw, ph },                    // above
        { m.x - TOUR_GAP - pw, cy, pw, ph },                    // left
    };
    for (int s = 0; s < 4 && out->side < 0; s++) {
        const TRect p = inside(side[s], in);
        if (valid(p) && !cover_of(p, m, labels, nlabels)) {
            out->panel = p;
            out->side = s;
        }
    }
    // 2. free space: the middle of the largest empty band across and along the content, the four corners; the least label area wins, then the spot nearest the mark
    if (out->side < 0) {
        enum { NI = 192 };
        int lo[NI], hi[NI], n = 0, at = 0;
        for (int i = -1; i < nlabels && n < NI; i++) {          // the rows' and columns' bands: the labels and the mark
            const TRect &l = i < 0 ? m : labels[i];
            if (l.x < fr.x + fr.w && l.x + l.w > fr.x && l.y < fr.y + fr.h && l.y + l.h > fr.y) {
                lo[n] = l.y - TOUR_LABEL_PAD;
                hi[n++] = l.y + l.h + TOUR_LABEL_PAD;
            }
        }
        const int gh = largest_gap(lo, hi, n, fr.y, fr.y + fr.h, &at);
        const TRect band_h = { cx, gh > ph ? at + (gh - ph) / 2 : at, pw, ph };
        n = 0;
        for (int i = -1; i < nlabels && n < NI; i++) {
            const TRect &l = i < 0 ? m : labels[i];
            if (l.x < fr.x + fr.w && l.x + l.w > fr.x && l.y < fr.y + fr.h && l.y + l.h > fr.y) {
                lo[n] = l.x - TOUR_LABEL_PAD;
                hi[n++] = l.x + l.w + TOUR_LABEL_PAD;
            }
        }
        const int gw = largest_gap(lo, hi, n, fr.x, fr.x + fr.w, &at);
        const int bx = gw > pw ? at + (gw - pw) / 2 : at;          // the column gap: at the mark's line (a rail item), under it and over it (a row across the page)
        const TRect cand[8] = { band_h, { bx, cy, pw, ph }, { bx, m.y + m.h + TOUR_GAP, pw, ph }, { bx, m.y - TOUR_GAP - ph, pw, ph }, { fr.x, fr.y, pw, ph },
                                { fr.x + fr.w - pw, fr.y, pw, ph }, { fr.x, fr.y + fr.h - ph, pw, ph }, { fr.x + fr.w - pw, fr.y + fr.h - ph, pw, ph } };
        int bc = 0;
        long bd = 0;
        for (int c = 0; c < 8; c++) {
            const TRect p = inside(cand[c], fr);
            if (!valid(p)) {
                continue;
            }
            const int cov = cover_of(p, m, labels, nlabels);
            const long dx = (p.x + p.w / 2) - (m.x + m.w / 2), dy = (p.y + p.h / 2) - (m.y + m.h / 2), d = dx * dx + dy * dy;
            if (out->side < 0 || cov < bc || (cov == bc && d < bd)) {
                out->panel = p;
                out->side = TOUR_SIDE_FREE;
                bc = cov;
                bd = d;
            }
        }
    }
    if (out->side < 0) {
        out->panel = centred;                                   // rule 4: nothing valid: centred, no connector; the mark stays
        out->cover = cover_of(centred, m, labels, nlabels);
        return;
    }
    out->cover = cover_of(out->panel, m, labels, nlabels);
    if (out->side == TOUR_SIDE_FREE) {
        return;                                                 // away from the mark: a connector would cross what lies between
    }
    // 3. the connector: a straight bar across the gap between the mark's edge and the panel's, only where both face each other and the bar crosses no label
    const TRect &p = out->panel;
    TRect cn = { 0, 0, 0, 0 };
    if (out->side == 0 || out->side == 2) {
        const int x0 = p.x > m.x ? p.x : m.x, x1 = p.x + p.w < m.x + m.w ? p.x + p.w : m.x + m.w;
        const int y0 = out->side == 0 ? m.y + m.h : p.y + p.h, y1 = out->side == 0 ? p.y : m.y;
        if (x1 - x0 >= 2 && y1 > y0) {
            cn = { (x0 + x1) / 2 - 1, y0, 2, y1 - y0 };
        }
    } else {
        const int y0 = p.y > m.y ? p.y : m.y, y1 = p.y + p.h < m.y + m.h ? p.y + p.h : m.y + m.h;
        const int x0 = out->side == 1 ? m.x + m.w : p.x + p.w, x1 = out->side == 1 ? p.x : m.x;
        if (y1 - y0 >= 2 && x1 > x0) {
            cn = { x0, (y0 + y1) / 2 - 1, x1 - x0, 2 };
        }
    }
    // never through another key, row or text: a bar down or up crosses every line whose text lies in its height (anywhere across the page), a bar to the
    // side every column whose text lies in its width at the mark's height
    const TRect band = out->side == 0 || out->side == 2 ? TRect{ -100000, cn.y, 200000, cn.h } : TRect{ cn.x, m.y, cn.w, m.h };
    for (int i = 0; cn.w > 0 && i < nlabels; i++) {
        if (trect_meets(band, labels[i]) && !own_label(labels[i], m)) {
            cn = { 0, 0, 0, 0 };
        }
    }
    out->conn = cn;
}

void (*tour_place_log)(const char *line);

void tour_place(const TRect &elem, bool found, const TRect &markarea, const TRect &content, const TRect *avoid, int navoid, const TRect *labels, int nlabels,
                int pw, int ph, TourPlace *out)
{
    place(elem, found, markarea, content, avoid, navoid, labels, nlabels, pw, ph, out);
    if (!tour_place_log) {
        return;
    }
    const int cap = 160 + (navoid + nlabels) * 4 * 12;
    char *b = (char *)malloc((size_t)cap);
    if (!b) {
        return;
    }
    int o = snprintf(b, (size_t)cap, "%d %d %d %d %d  %d %d %d %d  %d %d %d %d  %d %d  %d %d  %d", found ? 1 : 0, elem.x, elem.y, elem.w, elem.h, markarea.x, markarea.y,
                     markarea.w, markarea.h, content.x, content.y, content.w, content.h, pw, ph, out->side, out->cover, navoid);
    for (int i = 0; i < navoid && o < cap; i++) {
        o += snprintf(b + o, (size_t)(cap - o), "  %d %d %d %d", avoid[i].x, avoid[i].y, avoid[i].w, avoid[i].h);
    }
    if (o < cap) {
        o += snprintf(b + o, (size_t)(cap - o), "  %d", nlabels);
    }
    for (int i = 0; i < nlabels && o < cap; i++) {
        o += snprintf(b + o, (size_t)(cap - o), "  %d %d %d %d", labels[i].x, labels[i].y, labels[i].w, labels[i].h);
    }
    tour_place_log(b);
    free(b);
}
