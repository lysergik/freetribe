# Branch patches

These are reference diffs saved before the extra branches were deleted. They
are not guaranteed to apply cleanly to the current `electribeos`; they were
cut from older trees and the DSP has moved since. The remote branches have
been deleted; these files are the archive.

| Patch | Origin | Use |
| --- | --- | --- |
| `freebuff-4473cb9-oscillator-cost.patch` | `freebuff/6369a704a2d151b9a11154b5` | Port the oscillator common/special split and re-measure. |
| `item4-filter-4d134ca-q12-filter.patch` | `experiment/item4-filter` | Q12 filter experiment; target measurement only. |
| `item4-envelope-3e9b7c3-q31-envelopes.patch` | `experiment/item4-envelope` | Rejected Q31 envelope experiment; evidence only. |

The combined `experiment/item4-fixed` tree is not saved separately: it is the
two experiments above applied together, and it was rejected as a unit.

Check before applying:

```sh
git apply --check docs/audits/patches/<patch>
```

If that fails, use `git show <commit>` or apply the patch by hand. Do not
force a stale patch onto the tree just to preserve the branch.
