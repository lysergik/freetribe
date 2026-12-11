/*
 * A parse-only stand-in for the optional fallback DSP loader image.
 *
 * `make -C test kernel_syntax` parses svc_dsp.c without a firmware build.
 * An empty image makes the fallback path compile and log "no fallback".
 */

#ifndef TEST_STUB_BFIN_LDR_FALLBACK_H
#define TEST_STUB_BFIN_LDR_FALLBACK_H

static const unsigned char bfin_ldr_fallback[] = {0x00};
static const unsigned int bfin_ldr_fallback_len = 0;

#endif /* TEST_STUB_BFIN_LDR_FALLBACK_H */
