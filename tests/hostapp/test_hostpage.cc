// T360: hostpage.h - a folder of 6000 entries (folders and files, mixed case, names that differ only in case) read page by page in constant memory: every entry exactly once,
// in the order of the host's listings, the total right, and a cursor that is the last entry of the page before.
#include "hostpage.h"
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <string>
#include <vector>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

struct E { std::string n; bool dir; };
static bool less(const E &a, const E &b) { return hostpage_cmp(a.dir, a.n.c_str(), b.dir, b.n.c_str()) < 0; }

int main()
{
    std::vector<E> all;
    srand(7);
    for (int i = 0; i < 6000; i++) {
        char b[40];
        snprintf(b, sizeof(b), "%c%05d.%s", (i % 3) ? 'a' + (i % 7) : 'A' + (i % 7), (i * 7919) % 100000, i % 11 ? "d64" : "CRT");
        all.push_back({ b, i % 50 == 0 });
    }
    std::vector<E> shuffled = all;                                    // the disk order: not sorted
    for (size_t i = shuffled.size() - 1; i > 0; i--) std::swap(shuffled[i], shuffled[rand() % (i + 1)]);
    std::vector<E> want = all;
    std::stable_sort(want.begin(), want.end(), less);
    // names are unique up to case here: drop collisions so the order is total
    std::vector<E> uniq;
    for (auto &e : want) if (uniq.empty() || strcasecmp(uniq.back().n.c_str(), e.n.c_str()) || uniq.back().dir != e.dir) uniq.push_back(e);
    std::vector<E> disk;
    for (auto &e : shuffled) for (auto &u : uniq) if (u.n == e.n && u.dir == e.dir) { disk.push_back(e); break; }
    std::vector<std::string> got;
    std::string after;
    bool adir = false;
    int pages = 0, total = 0;
    for (;;) {
        HostPageEntry out[100];
        HostPage x = { after.c_str(), adir, out, 100, 0, 0 };
        for (auto &e : disk) hostpage_add(&x, e.n.c_str(), e.dir, 5);
        total = x.total;
        pages++;
        if (!x.got) break;
        for (int i = 0; i < x.got; i++) got.push_back(std::string(out[i].dir ? "D" : "F") + out[i].name);
        after = out[x.got - 1].name;
        adir = out[x.got - 1].dir;
    }
    std::vector<std::string> exp;
    for (auto &u : uniq) exp.push_back(std::string(u.dir ? "D" : "F") + u.n);
    CHECK(total == (int)disk.size() && got == exp && pages == (int)((exp.size() + 99) / 100) + 1);
    // the cursor in the middle of the folders; an empty folder; a page of one
    HostPageEntry o1[1];
    HostPage y = { "", false, o1, 1, 0, 0 };
    CHECK(y.total == 0 && y.got == 0);
    for (auto &e : disk) hostpage_add(&y, e.n.c_str(), e.dir, 1);
    CHECK(y.got == 1 && y.total == (int)disk.size() && o1[0].dir && std::string("D") + o1[0].name == exp[0]);
    HostPage z = { "zzz", false, o1, 1, 0, 0 };
    for (auto &e : disk) hostpage_add(&z, e.n.c_str(), e.dir, 1);
    CHECK(z.got == 0 && z.total == (int)disk.size());
    // T419: the entry carries the date
    HostPage w = { "", false, o1, 1, 0, 0 };
    hostpage_add(&w, "a.rom", false, 5, 0x5E210007u);
    CHECK(w.got == 1 && o1[0].mtime == 0x5E210007u && o1[0].size == 5);
    printf("hostpage: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
