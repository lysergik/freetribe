# DSP fallback images

## attenuate.ldr

`attenuate.ldr` is the protocol-compatible fallback, built from the local DSP
kernel and the upstream `attenuate` module with `-mcpu=bf523`. It is 19,764
bytes.

SHA-256:

    74853a15e7670a983ffb572dd1b83f26fd4d76efbe407ad71ee4f81cd40395af

It is the default `EOS_DSP_FALLBACK_LDR`. It sends this build's
`SYSTEM_READY` and runs a simple stereo attenuator.

## HACKTRIBE_BF523.ldr

`HACKTRIBE_BF523.ldr` is the exact 271,008-byte BF523 loader stream extracted
from `HACKTRIBE.bin` at `0xC00F9E10` in the
[electribe2-re](https://github.com/vanasoft23/electribe2-re) repository.

SHA-256:

    83259e30eec2c6586c3756fa3a75d1f831f02e2436d950c4fdb648322a9ca774

This is Korg firmware and is **not tracked or redistributed** here. Keep a
local copy at `dsp/firmware/HACKTRIBE_BF523.ldr` if you have one; the path is
gitignored. The build uses it only when it exists and is selected explicitly.
It proves the SPI1 boot path, but the stock CPU protocol is not implemented
here, so it does not yet give this CPU control of the DSP.
