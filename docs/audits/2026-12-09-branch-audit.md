# Branch audit — 2026-12-09

Scope: every remote branch except `main`. Purpose: identify what is worth
collecting before the extra branches are deleted, so the repository keeps only
`electribeos` and `main`.

No branch was merged, pushed or deleted. The patches are in
[`patches/`](patches/).

## Summary

| Branch | Tip | Unique commits | Verdict |
| --- | --- | --- | --- |
| `experiment/item4-filter` | `4d134ca` | `4d134ca Measure the Q12 filter alone` | **Keep as an archived experiment.** It is the only fixed-point candidate still worth a target measurement. |
| `experiment/item4-envelope` | `de5537a` | `3e9b7c3`, `4d134ca`, `de5537a` | **Delete after archiving.** Q31 envelopes lost on the host and increased the float count; the branch is a preserved experiment, not a merge candidate. |
| `experiment/item4-fixed` | `0c5e58b` | `0c5e58b Preserve the Q31 and Q12 experiment` | **Delete.** It is the combined experiment; it contains nothing that the filter and envelope patches do not already contain, and the combined result was rejected. |
| `freebuff/6369a704a2d151b9a11154b5` | `4473cb9` | `fda10c8`, `9065858`, `4473cb9` | **Collect `4473cb9`; then delete.** The dead-engine removal and oscillator-control wiring are represented by the integration branch's `80687dd`; the final oscillator split is not. |

`electribeos` remains the integration branch. `main` remains the legacy
history. The two are unrelated and cannot form a pull request.

## `freebuff/6369a704a2d151b9a11154b5`

The branch is based on `7f90cf1`, so it predates the shared-parameter and
transport fix (`3f21556`) and the later integration merge.

Unique commits:

```text
fda10c8 Remove the dead CPU engine and voice pool
9065858 Wire the stored oscillator controls
4473cb9 Recover the oscillator cost by splitting the common path
```

`80687dd` on `electribeos` already contains the dead-engine removal and the
M6 oscillator-control work. The remaining useful change is `4473cb9`:

- splits `_osc` into an inlined `_osc_common` and a `_osc_special` path;
- caches a per-slot `c_special` bitmask so analog/wavetable/phase-distortion
  parts do not pay for FM, noise or Karplus register pressure;
- moves FM ratios and noise coefficients into per-slot arrays;
- reports recovering about 107 thousand instructions a block on the default
  patch.

This is a performance change, not a feature. It should be ported onto the
current `electribeos` after the concurrent work settles, then measured with
`bench_dsp` and `icount`. The saved patch is
[`patches/freebuff-4473cb9-oscillator-cost.patch`](patches/freebuff-4473cb9-oscillator-cost.patch).
It was cut against the old tree and does not apply cleanly to current
`electribeos`; treat it as a reference diff, not a `git am` candidate.

## `experiment/item4-filter`

Commit `4d134ca` converts the filter state and coefficients to Q12:

- adds `eos_dsp_fixed.h` with Q12/Q31 conversion and saturation helpers;
- converts `_filter` to integer state and Q12 multiply;
- adds `cutoff_damp_q` and `fgain_q` to the voice/part state;
- leaves the output conversion at the filter edge.

The commit message records a 32-voice median of 2,054,228 instructions against
a 1,787,853 baseline, with float down to 298,018. It is slower on the host,
but it is the only experiment where the target may change the answer: the
Blackfin has no FPU, so removing 16,192 float operations can still win there.
`TODO.md` item 4 says this branch is the one to measure on hardware.

Action: keep the patch, delete the branch after the patch is reviewed. Do not
merge it into the mainline until a target cycle count shows a win.

Patch: [`patches/item4-filter-4d134ca-q12-filter.patch`](patches/item4-filter-4d134ca-q12-filter.patch).

## `experiment/item4-envelope`

Commit `3e9b7c3` converts the envelope stages to Q31 using the same fixed
point helper. The recorded result is worse on both counts: the 32-voice median
rises to 1,797,946 and the float count rises to 318,946. `TODO.md` rejects it.

Action: archive the patch as evidence, then delete the branch. It is not a
merge candidate.

Patch: [`patches/item4-envelope-3e9b7c3-q31-envelopes.patch`](patches/item4-envelope-3e9b7c3-q31-envelopes.patch).

## `experiment/item4-fixed`

Commit `0c5e58b` combines the Q31 envelope and Q12 filter experiments. The
recorded result is the worst of the three: 2,064,234 instructions and a
302,754 float count. The branch exists only to preserve the combined tree.

Action: delete. The filter and envelope patches above cover the useful
content; the combination is rejected.

## `main`

`main` is the legacy upstream history. It has no common ancestor with
`electribeos`. Keep it as the reference line; do not delete it, and do not
open a PR from `electribeos` to it.

## Collection order

1. Let the concurrent `electribeos` work finish.
2. Port `4473cb9` onto `electribeos` as its own task; run the host suite and
   measure the oscillator path before and after.
3. Keep `item4-filter` as an experiment patch; schedule it only when a board
   can report a real cycle count.
4. Keep the envelope patch as evidence of a rejected experiment.
5. Delete `freebuff/...`, `experiment/item4-envelope` and
   `experiment/item4-fixed` after the patches are in the repository.
6. Delete `experiment/item4-filter` after the target measurement is recorded,
   or keep it as a tagged archive if the project prefers branches to patches.

Remote deletion commands, for after review:

```sh
git push origin --delete freebuff/6369a704a2d151b9a11154b5
git push origin --delete experiment/item4-envelope
git push origin --delete experiment/item4-fixed
# Keep experiment/item4-filter until the target measurement is recorded.
```

Do not run those commands while another agent is working on `electribeos`.
