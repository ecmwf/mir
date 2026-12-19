# SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0


import sys

import pytest

from mir.tools import transform_cache_create as tool


def test_parse_transform():
    assert tool.parse_transform("T639:O640") == (639, "O640")
    assert tool.parse_transform("t63:0.25/0.5") == (63, [0.25, 0.5])

    for invalid in ("T639", "639:O640", "T:O640", "T639:", "Tx:O640"):
        with pytest.raises(ValueError):
            tool.parse_transform(invalid)


def test_parse_options():
    assert tool.parse_options(["--atlas-trans-fft=fftw-measure", "--intgrid=none"]) == {
        "atlas-trans-fft": "fftw-measure",
        "intgrid": "none",
    }

    for invalid in ("atlas-trans-fft=fftw-measure", "--intgrid", "--=none"):
        with pytest.raises(ValueError):
            tool.parse_options([invalid])


def test_spectral_message():
    eccodes = pytest.importorskip("eccodes")

    h = eccodes.codes_new_from_message(tool.spectral_message(21))
    try:
        assert eccodes.codes_get(h, "gridType") == "sh"
        assert eccodes.codes_get(h, "J") == 21
        assert eccodes.codes_get(h, "numberOfValues") == 22 * 23
    finally:
        eccodes.codes_release(h)


def test_main(monkeypatch, capsys):
    pytest.importorskip("eccodes")

    # (twice: the second finds the caches of the first)
    monkeypatch.setattr(sys, "argv", ["mir-transform-cache-create", "T21:F16", "T21:2/2"])
    tool.main()
    tool.main()

    assert capsys.readouterr().out.count("T21 to F16: ") == 4
