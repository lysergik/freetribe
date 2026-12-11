# Stock BF523 fallback image

`HACKTRIBE_BF523.ldr` is the exact 271,008-byte BF523 loader stream extracted
from `HACKTRIBE.bin` at `0xC00F9E10` in the
[electribe2-re](https://github.com/vanasoft23/electribe2-re) repository.

SHA-256:

    83259e30eec2c6586c3756fa3a75d1f831f02e2436d950c4fdb648322a9ca774

This is Korg firmware. Keep it local; do not redistribute it without checking
the license. The build uses it only as the optional
`EOS_DSP_FALLBACK_LDR` image. It proves the SPI1 boot path with the stock
image, but the stock CPU protocol is not implemented here, so it does not yet
give this CPU control of the DSP. A freetribe module built with the same
`dsp_protocol` is the preferred fallback.
