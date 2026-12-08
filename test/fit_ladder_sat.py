#!/usr/bin/env python3
#
# Fit the ladder saturator's polynomial and print the C for it.
#
#     ./fit_ladder_sat.py          print the fit and the function body
#     ./fit_ladder_sat.py --check  exit 1 unless the fit meets the bound
#
# The curve is tanh on 0..SPAN as an odd polynomial in x, x*(c0 + c1 x^2 +
# ...), which is what common/apps/electribeos/eos_sat.c evaluates. Nothing
# here is clever: weighted least squares with the weights pushed toward the
# points with the largest error (Lawson's iteration), then evaluated in single
# precision at a fine grid because that is how the engine will evaluate it.
#
# The script does not edit the source. Paste the printed body into eos_sat.c,
# run the render tests, and commit both together: test_dsp.c pins the curve to
# BOUND, so a coefficient that drifts without this file being rerun fails.

import math
import struct
import sys

SPAN = 2.5        # Input range the fit covers, and the clamp.
DEGREE = 7        # Number of coefficients: odd powers 1..2*DEGREE-1.
BOUND = 2.2e-4    # Worst error allowed, as in eos_sat.h.
POINTS = 1500
ITERATIONS = 300


def f32(value):
    """Round a double to the nearest single, as the engine's float would be."""
    return struct.unpack("f", struct.pack("f", value))[0]


def f32_scale(a, b):
    return f32(f32(a) * f32(b))


def solve(matrix, rhs):
    """Gaussian elimination with partial pivoting, for a small dense system."""
    size = len(rhs)
    rows = [row[:] + [rhs[i]] for i, row in enumerate(matrix)]

    for col in range(size):

        pivot = max(range(col, size), key=lambda r: abs(rows[r][col]))
        rows[col], rows[pivot] = rows[pivot], rows[col]

        for r in range(size):

            if r == col:
                continue

            factor = rows[r][col] / rows[col][col]

            for k in range(col, size + 1):
                rows[r][k] -= factor * rows[col][k]

    return [rows[i][size] / rows[i][i] for i in range(size)]


def fit():
    """Coefficients of the odd polynomial, fitted by reweighted least squares."""

    xs = [SPAN * (i + 0.5) / POINTS for i in range(POINTS)]
    ys = [math.tanh(x) for x in xs]
    weights = [1.0] * POINTS
    coefficients = None

    for _ in range(ITERATIONS):

        matrix = [[0.0] * DEGREE for _ in range(DEGREE)]
        rhs = [0.0] * DEGREE

        for i, x in enumerate(xs):

            powers = [x ** (2 * k + 1) for k in range(DEGREE)]
            weight = weights[i] ** 2

            for r in range(DEGREE):
                rhs[r] += weight * powers[r] * ys[i]

                for c in range(DEGREE):
                    matrix[r][c] += weight * powers[r] * powers[c]

        coefficients = solve(matrix, rhs)

        errors = []

        for i, x in enumerate(xs):
            approx = sum(coefficients[k] * x ** (2 * k + 1)
                         for k in range(DEGREE))
            errors.append(abs(approx - ys[i]))

        worst = max(errors)
        weights = [weights[i] * (1.0 + 2.0 * errors[i] / worst)
                   for i in range(POINTS)]
        scale = max(weights)
        weights = [w / scale for w in weights]

    return [f32(c) for c in coefficients]


def evaluate(coefficients, x):
    """The engine's evaluation, in single precision, clamp included."""

    x = f32(max(-SPAN, min(SPAN, x)))
    u = f32_scale(x, x)
    acc = coefficients[-1]

    for c in coefficients[-2::-1]:
        acc = f32(f32_scale(acc, u) + c)

    return f32(f32_scale(x, acc))


def worst_error(coefficients):
    """Largest deviation from tanh across the range, in single precision."""

    worst = 0.0
    at = 0.0

    for i in range(-20000, 20001):

        x = SPAN * i / 20000.0
        err = abs(evaluate(coefficients, x) - math.tanh(x))

        if err > worst:
            worst = err
            at = x

    return worst, at


def emit(coefficients):
    """The body of eos_ladder_sat, ready to paste."""

    terms = ["%#.17gf" % c for c in coefficients]
    lines = []
    indent = "                "
    depth = 1

    lines.append(indent + "return x * (" + terms[0] + " +")

    for term in terms[1:-1]:
        lines.append(" " * (indent.__len__() + 4 * depth) + "u * (" + term +
                     " +")
        depth += 1

    lines.append(" " * (indent.__len__() + 4 * depth) + "u * " + terms[-1] +
                 ")" * depth + ";")

    return "\n".join(lines)


def main():
    coefficients = fit()
    worst, at = worst_error(coefficients)

    print("fit: tanh on 0..%.3g, %d coefficients, %d points" %
          (SPAN, DEGREE, POINTS))
    print("worst error %.6e at x=%+.4f (bound %.1e)" % (worst, at, BOUND))
    print()
    print("coefficients:")

    for i, c in enumerate(coefficients):
        print("    c%d = %r" % (i, c))

    print()
    print("    return x * (...):")
    print(emit(coefficients))

    if worst > BOUND:
        print("\nthe fit misses the bound: raise DEGREE or lower SPAN",
              file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
