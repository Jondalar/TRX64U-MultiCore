// The host's web page as data (T360 D8): the files of host/web/, packed with gzip and linked into the application as read-only arrays
// (webui_pkg.inc, made by host/web/build.py). Served as /w/<version>/<name>; the page itself also at "/".
#ifndef HOST_WEBPKG_H
#define HOST_WEBPKG_H

struct WebPkgFile {
    const char *name, *type;
    const unsigned char *gz;
    unsigned gz_len, raw_len;
};

const char *webpkg_version();                       // 8 hex digits
int webpkg_count();
const WebPkgFile *webpkg_at(int i);
const WebPkgFile *webpkg_find(const char *name);    // by name, no version; null when there is none

#endif
