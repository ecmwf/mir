#!/usr/bin/env python3

# SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0


"""Create the caches of spectral transforms ahead of time.

Some of what a spectral transform needs is costly to make and worth keeping: measured FFT plans (FFTW "wisdom", with
--atlas-trans-fft=fftw-measure, minutes per grid) and tables of Legendre polynomials (--atlas-trans-legendre=table, or
the "local" transforms). MIR makes them when first needed and caches them, which is then paid for by whichever job
comes first. This tool pays for it instead: it runs the job, for each transform asked, on a field of zeros.

The caches depend on the job's options as well as on the grid, so the options given here have to be those of the jobs
to come (the transform options, and those that decide the grid transformed to, as --intgrid). Tables of Legendre
polynomials also depend on the truncation. Measured FFT plans alone do not: one cache per grid serves every truncation,
so one transform per grid is enough here.
Caching has to be on (it is by default, see mir.cache()), and the caches are written where MIR is configured to.
"""

import argparse
import time

import mir


def spectral_message(truncation: int) -> bytes:
    """A GRIB message of spherical harmonics of a truncation, all zero (requires eccodes)"""
    import eccodes
    import numpy as np

    h = eccodes.codes_grib_new_from_samples("sh_ml_grib2")
    try:
        for key in ("J", "K", "M"):
            eccodes.codes_set(h, key, truncation)
        eccodes.codes_set_values(h, np.zeros((truncation + 1) * (truncation + 2)))
        return eccodes.codes_get_message(h)
    finally:
        eccodes.codes_release(h)


def parse_transform(text: str):
    """'T639:O640' as (639, 'O640'); a grid of increments, as '0.25/0.25', as a list of numbers"""
    truncation, sep, grid = text.partition(":")
    if not sep or not grid or truncation[:1] not in ("T", "t") or not truncation[1:].isdigit():
        raise ValueError(f"Invalid '{text}', expected T<truncation>:<grid>, as T639:O640.")

    try:
        grid = [float(increment) for increment in grid.split("/")]
    except ValueError:
        pass  # (a named grid)

    return int(truncation[1:]), grid


def parse_options(tokens) -> dict:
    """'--key=value' tokens as job options"""
    options = {}
    for token in tokens:
        key, sep, value = token.removeprefix("--").partition("=")
        if not token.startswith("--") or not sep or not key:
            raise ValueError(f"Invalid '{token}', expected --key=value.")
        options[key.strip()] = value
    return options


def main():
    p = argparse.ArgumentParser(
        description="Create the caches of spectral transforms (measured FFT plans, Legendre tables) ahead of time",
        epilog="Other options, as --key=value, are the job's (as mir's): give those of the jobs to come, e.g. "
        "--atlas-trans-fft=fftw-measure --atlas-trans-fft-precision=fp32 --intgrid=none. "
        "Example: %(prog)s T639:O640 T1279:O1280 --atlas-trans-fft=fftw-measure",
    )
    p.add_argument(
        "transform",
        nargs="+",
        help="T<truncation>:<grid>, the truncation of the input and the grid asked of the job (a name, or increments "
        "as 0.25/0.25)",
    )
    args, unknown_args = p.parse_known_args()

    try:
        transforms = [parse_transform(text) for text in args.transform]
        options = parse_options(unknown_args)
    except ValueError as e:
        p.error(str(e))

    for truncation, grid in transforms:
        name = f"T{truncation} to {grid if isinstance(grid, str) else '/'.join(f'{x:g}' for x in grid)}"
        print(f"{name}: ...", flush=True)

        start = time.perf_counter()
        job = mir.Job(grid=grid, **options)
        job.execute(mir.GribMemoryInput(spectral_message(truncation)), mir.EmptyOutput())

        print(f"{name}: {time.perf_counter() - start:.1f} s")

    # a second run of a transform finds its caches, and takes seconds: that is the check that they were made
    print("Done. Running this again shows, by its times, that the caches are found.")


if __name__ == "__main__":
    main()
