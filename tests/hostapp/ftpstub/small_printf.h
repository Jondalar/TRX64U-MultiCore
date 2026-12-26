#pragma once
#include <stdarg.h>
#include <stddef.h>
extern "C" int _my_vnprintf(void (*putc)(char c, void **param), void **param, size_t maxlen, const char *fmt, va_list ap);
