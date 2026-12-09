/*
 * A parse-only stand-in for the generated DSP loader image.
 *
 * `make -C test kernel_syntax` parses svc_dsp.c without a firmware build, so
 * the real `build/generated/resources/bfin_ldr.h` does not exist. Nothing
 * links against this: the firmware build generates its own header and the
 * checked-in copy is refused (see CMakeLists.txt).
 */

#ifndef TEST_STUB_BFIN_LDR_H
#define TEST_STUB_BFIN_LDR_H

static const unsigned char bfin_ldr[] = {0x00};
static const unsigned int bfin_ldr_len = 0;

#endif /* TEST_STUB_BFIN_LDR_H */
