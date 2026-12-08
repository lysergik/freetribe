/*
 * A parse-only stand-in for cjlano/tinyprintf.
 *
 * cpu/lib/tinyprintf is a submodule and is not checked out on every machine,
 * so `make -C test kernel_syntax` cannot see its header. Only the names the
 * kernel sources use are declared, and nothing links against this: it must
 * never be on an include path that builds firmware.
 */

#ifndef TEST_STUB_TINYPRINTF_H
#define TEST_STUB_TINYPRINTF_H

#include <stdarg.h>
#include <stddef.h>

int tfp_vsnprintf(char *str, size_t size, const char *format, va_list ap);
int tfp_snprintf(char *str, size_t size, const char *format, ...);

#endif
