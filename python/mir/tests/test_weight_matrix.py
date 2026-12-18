# SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0


import numpy as np
import pytest
from mir.weight_matrix import WeightMatrix
from mir.weight_matrix import _select_indices
from scipy import sparse

import mir

GRIDS = [
    "1/1",
    dict(grid=[2, 2]),
    "H4n",
    "ORCA2_T",
    dict(latitudes=[1, 2, 3], longitudes=[4, 5, 6]),
]


@pytest.fixture
def simple():
    # 3x4:  row0=[1,0,2,0]  row1=[0,3,0,0]  row2=[0,0,0,4]
    data = np.array([1.0, 2.0, 3.0, 4.0])
    indices = np.array([0, 2, 1, 3])
    indptr = np.array([0, 2, 3, 4])
    return sparse.csr_array((data, indices, indptr), shape=(3, 4))


@pytest.fixture
def identity():
    return sparse.csr_array(sparse.eye(5, format="csr"))


def test_from_csr_passthrough(simple):
    wm = WeightMatrix.from_csr(simple)
    assert isinstance(wm.to_csr(), sparse.csr_array)
    np.testing.assert_array_equal(wm.to_csr().toarray(), simple.toarray())


def test_from_csr_matrix(simple):
    wm = WeightMatrix.from_csr(sparse.csr_matrix(simple))
    assert isinstance(wm.to_csr(), sparse.csr_array)
    np.testing.assert_array_equal(wm.to_csr().toarray(), simple.toarray())


def test_from_csr_invalid():
    with pytest.raises(TypeError):
        WeightMatrix(np.eye(3))


def test_repr(simple):
    wm = WeightMatrix.from_csr(simple)
    assert "WeightMatrix" in repr(wm)
    assert "3, 4" in repr(wm)


@pytest.mark.parametrize("ext", [".mat", ".npz"])
def test_file_roundtrip(tmp_path, simple, ext):
    wm = WeightMatrix.from_csr(simple)
    out = wm.to_file(tmp_path / f"test{ext}")
    assert out.suffix == ext
    back = WeightMatrix.from_file(out)
    np.testing.assert_allclose(back.to_csr().toarray(), simple.toarray())


def test_from_file_unsupported_raises(tmp_path):
    with pytest.raises(ValueError, match="from_file"):
        WeightMatrix.from_file(tmp_path / "weights.txt")


def test_to_file_unsupported_raises(tmp_path, simple):
    wm = WeightMatrix.from_csr(simple)
    with pytest.raises(ValueError, match="to_file"):
        wm.to_file(tmp_path / "weights.txt")


def test_mat_roundtrip_identity(tmp_path, identity):
    wm = WeightMatrix.from_csr(identity)
    back = WeightMatrix.from_mat(wm.to_mat(tmp_path / "id"))
    np.testing.assert_allclose(back.to_csr().toarray(), identity.toarray())


def test_edit_with_lil_rows_data_and_roundtrip(tmp_path):
    """Instructive workflow: edit rows in LIL, convert back, apply, and persist."""

    # interpolation-like 4x5 matrix
    # [  .   0.6   .   0.4   . ]
    # [  .    .   1.0   .    . ]
    # [ 0.3   .    .    .   0.7]
    # [  .   0.2  0.5  0.3   . ]
    data = np.array([0.6, 0.4, 1.0, 0.3, 0.7, 0.2, 0.5, 0.3])
    indices = np.array([1, 3, 2, 0, 4, 1, 2, 3])
    indptr = np.array([0, 2, 3, 5, 8])
    wm = WeightMatrix.from_csr(sparse.csr_array((data, indices, indptr), shape=(4, 5)))

    # Edit row 2 using direct row/data lists.
    m = wm.to_lil()
    m.rows[2] = [0]
    m.data[2] = [1.0]
    wm2 = WeightMatrix.from_lil(m)

    field = np.array([1.0, 2.0, 3.0, 4.0, 5.0])
    result = wm2.to_csr() @ field
    np.testing.assert_allclose(result, [2.8, 3.0, 1.0, 3.1])

    # Update the same row again: 0.1*field[0] + 0.9*field[4] = 4.6
    m = wm2.to_lil()
    m.rows[2] = [0, 4]
    m.data[2] = [0.1, 0.9]
    wm3 = WeightMatrix.from_lil(m)

    result2 = wm3.to_csr() @ field
    np.testing.assert_allclose(result2[2], 4.6)

    # unified file API roundtrip
    written = wm3.to_file(tmp_path / "weights_demo.npz")
    reloaded = WeightMatrix.from_file(written)
    np.testing.assert_allclose(reloaded.to_csr().toarray(), wm3.to_csr().toarray())


def test_weight_matrix_file_helpers(tmp_path):
    wm = WeightMatrix.from_csr(sparse.csr_array(sparse.eye(4, format="csr")))
    src = wm.to_file(tmp_path / "source.mat")
    loaded = WeightMatrix.from_file(src)
    np.testing.assert_allclose(loaded.to_csr().toarray(), wm.to_csr().toarray())


@pytest.mark.parametrize("src_ext,dst_ext", [(".mat", ".npz"), (".npz", ".mat")])
def test_file_convert_roundtrip(tmp_path, src_ext, dst_ext):
    wm = WeightMatrix.from_csr(sparse.csr_array(sparse.eye(4, format="csr")))
    src = wm.to_file(tmp_path / f"src{src_ext}")
    dst = WeightMatrix.from_file(src).to_file(tmp_path / f"dst{dst_ext}")
    np.testing.assert_allclose(WeightMatrix.from_file(dst).to_csr().toarray(), wm.to_csr().toarray())


@pytest.mark.parametrize("input_grid", ["H4n", {"grid": "H4n"}])
@pytest.mark.parametrize("output_grid", ["O4", {"grid": "O4"}])
def test_from_regrid_and_persist(tmp_path, input_grid, output_grid):
    out = tmp_path / "weights.npz"

    wm = WeightMatrix.from_regrid(
        in_grid=input_grid,
        out_grid=output_grid,
        interpolation="nearest-neighbour",
        nclosest=1,
    )
    wm.to_file(out)

    assert isinstance(wm, WeightMatrix)
    assert out.exists()


@pytest.mark.parametrize(
    "in_features, out_features, rows",
    [
        ([], [], [0, 1, 2]),
        ([], [0, 2], [0, 2]),
        ([2], [], [0]),
        ([1, 3], [0, 1], [1]),
        ([0], [1, 2], []),
    ],
)
def test_select_indices(simple, in_features, out_features, rows):
    expected = np.zeros(simple.shape)
    expected[rows] = simple.toarray()[rows]

    result = _select_indices(simple, in_features, out_features, atol=0)
    assert result.shape == simple.shape
    np.testing.assert_array_equal(result.toarray(), expected)


def test_select_indices_tuples(simple):
    # tuples as lists (a tuple would index several axes)
    np.testing.assert_array_equal(
        _select_indices(simple, (1, 3), (0, 1), atol=0).toarray(),
        _select_indices(simple, [1, 3], [0, 1], atol=0).toarray(),
    )


@pytest.mark.parametrize("in_features, out_features", [([-1], []), ([], [-1]), ([4], []), ([], [3])])
def test_select_indices_out_of_range_raises(simple, in_features, out_features):
    with pytest.raises(ValueError):
        _select_indices(simple, in_features, out_features, atol=0)


def test_select_indices_drops_approximately_zero_weights():
    m = sparse.csr_array([[1.0, 1e-15], [0.0, 1e-15]])

    np.testing.assert_array_equal(_select_indices(m, [], [], atol=1e-12).toarray(), [[1, 0], [0, 0]])
    assert _select_indices(m, [1], [], atol=1e-12).nnz == 0


def test_from_feature_regrid():
    regrid = dict(in_grid="H4n", out_grid="O4", interpolation="linear")
    nonzero = np.abs(WeightMatrix.from_regrid(**regrid).to_csr().toarray()) > 1e-12

    in_features = list(range(0, nonzero.shape[1], 3))
    out_features = list(range(0, nonzero.shape[0], 2))
    wm = WeightMatrix.from_feature_regrid(**regrid, in_indices=in_features, out_indices=out_features)

    rows, cols = (np.unique(i) for i in wm.to_csr().nonzero())

    expected_rows = [i for i in out_features if nonzero[i, in_features].any()]
    assert wm.shape == nonzero.shape
    assert len(expected_rows) > 0
    np.testing.assert_array_equal(rows, expected_rows)
    np.testing.assert_array_equal(cols, np.flatnonzero(nonzero[expected_rows].any(axis=0)))


def test_from_feature_regrid_in_indices_only():
    regrid = dict(in_grid="H4n", out_grid="O4", interpolation="linear")
    full = WeightMatrix.from_regrid(**regrid).to_csr()
    assert np.all(np.abs(full.data) > 1e-12)

    # with no stored (near-)zeros, surviving columns include all in_indices with stored weights
    in_indices = np.unique(full.indices)[::3].tolist()
    wm = WeightMatrix.from_feature_regrid(**regrid, in_indices=in_indices)

    cols = np.unique(wm.to_csr().nonzero()[1])
    assert set(in_indices) <= set(cols)


def test_from_regrid_invalid_grid_type_raises():
    with pytest.raises(TypeError, match="Expected grid"):
        WeightMatrix.from_regrid(
            in_grid=object(),
            out_grid={"grid": "O32"},
            interpolation="nearest-neighbour",
        )


@pytest.mark.parametrize("in_grid, out_grid", [(a, b) for a in GRIDS for b in GRIDS if a != b])
def test_make_matrix_with_spec_str(tmp_path, in_grid, out_grid):
    in_grid_obj = mir.Grid(in_grid)
    out_grid_obj = mir.Grid(out_grid)

    output_file = tmp_path / "weights.npz"

    result = WeightMatrix.from_regrid(
        in_grid=in_grid_obj.spec_str,
        out_grid=out_grid_obj.spec_str,
        interpolation="nearest-neighbour",
        nclosest=1,
    )
    result.to_file(output_file)

    assert output_file.exists()
    assert isinstance(result, WeightMatrix)


def write_scrip(path, rows, cols, weights, shape, base=1):
    """SCRIP weights (netCDF): links (unsorted, of the index base) and weights"""
    netCDF4 = pytest.importorskip("netCDF4")

    with netCDF4.Dataset(path, "w") as ds:
        ds.createDimension("dst_grid_size", shape[0])
        ds.createDimension("src_grid_size", shape[1])
        ds.createDimension("num_links", len(weights))
        ds.createDimension("num_wgts", 1)
        ds.createVariable("dst_address", "i4", ("num_links",))[:] = np.asarray(rows) + base
        ds.createVariable("src_address", "i4", ("num_links",))[:] = np.asarray(cols) + base
        ds.createVariable("remap_matrix", "f8", ("num_links", "num_wgts"))[:] = np.asarray(weights)[:, None]
    return path


@pytest.mark.parametrize("base", [0, 1])
def test_from_scrip_weights(tmp_path, simple, base):
    coo = simple.tocoo()
    order = [3, 1, 0, 2]  # unsorted links
    path = write_scrip(tmp_path / "w.nc", coo.row[order], coo.col[order], coo.data[order], simple.shape, base)

    wm = WeightMatrix.from_scrip_weights(path, base=base)
    np.testing.assert_array_equal(wm.to_csr().toarray(), simple.toarray())


def test_from_scrip_weights_out_of_shape(tmp_path):
    path = write_scrip(tmp_path / "w.nc", [0, 3], [0, 0], [0.5, 0.5], (3, 4))
    with pytest.raises(ValueError, match="out of the shape"):
        WeightMatrix.from_scrip_weights(path)
