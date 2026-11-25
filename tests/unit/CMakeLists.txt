# SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

set(TESTS
#    MIR-333
#    MIR-356
    area
    atlas
    bounding_box
    compat
    formula
    in_memory_cache
    grib_basic_angle
    grib_encoding
    grib_gridspec
    grib_input_gridspec
    grib_rotated_ll
    grib_scanning_mode
    increments
    intgrid
    intgrid.sh2grid
    missing_value
    packing
    spectral_order
    style
    vector-space
    wind)


foreach(_t ${TESTS})
    string(REGEX REPLACE "[.-]" "_" _name ${_t})
    ecbuild_add_test(
        TARGET            mir_tests_unit_${_name}
        SOURCES           ${_t}.cc
        LIBS              mir
        ENVIRONMENT       ${_testEnvironment}
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endforeach()


# caches used from several threads (not mir's typical use): registered, disabled, run on demand
ecbuild_add_test(
    TARGET            mir_tests_unit_in_memory_cache_threads
    SOURCES           in_memory_cache.threads.cc
    LIBS              mir
    ENVIRONMENT       ${_testEnvironment}
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(mir_tests_unit_in_memory_cache_threads PROPERTIES DISABLED TRUE)



# in-memory cache capacities below the cache files footprint, per cache file loader (see cache.cc)
foreach(_loader counted-file-io tmp-counted-shmem)
    ecbuild_add_test(
        TARGET            mir_tests_unit_cache_${_loader}
        SOURCES           cache.cc
        LIBS              mir
        ENVIRONMENT       ${_testEnvironment}
                          MIR_LEGENDRE_LOADER=${_loader}
                          MIR_MATRIX_LOADER=${_loader}
                          MIR_COEFFICIENT_CACHE=1
                          MIR_MATRIX_CACHE_MEMORY_FOOTPRINT=1
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endforeach()

ecbuild_add_test(
    TARGET            mir_tests_unit_legendre_shared_memory_loader
    SOURCES           legendre_shared_memory_loader.cc
    LIBS              mir
    ENVIRONMENT       ${_testEnvironment} MIR_LEGENDRE_LOADER=tmp-shmem
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
)

if(ENABLE_BUILD_TOOLS)
    ecbuild_configure_file(grib_fail_decode.sh.in grib_fail_decode.sh)

    foreach(_t
            MIR-637.001.grib2
            MIR-637.002.grib2)
        ecbuild_add_test(
            TARGET            mir_tests_unit_grib_fail_decode_${_t}
            COMMAND           ${CMAKE_CURRENT_BINARY_DIR}/grib_fail_decode.sh
            ARGS              --dryrun ${_t}
            ENVIRONMENT       ${_testEnvironment} MIR_GRIB_CHECK_IS_MESSAGE_VALID=1
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            TEST_PROPERTIES   WILL_FAIL TRUE
        )
    endforeach()

    foreach(_t
            gridName=F1280.area=55_65_0_145.grib1
            gridName=F1280.area=55_65_0_145.grib2
            gridName=N320.area=5_75_-50_180.grib2)
        ecbuild_add_test(
            TARGET            mir_tests_unit_grib_decode_${_t}
            COMMAND           mir-get-data
            ARGS              ${_t} --diff-ecc --tolerance-lat=1e-3 --tolerance-lon=1e-3
            ENVIRONMENT       ${_testEnvironment}
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endforeach()
endif()

# disabled meanwhile: of a gridSpec reference of former eckit::geo bounding boxes, re-pinned with the GRIB geometry by gridSpec
foreach(_t
        mir_tests_unit_grib_gridspec
    )
    if(TEST ${_t})
        set_tests_properties(${_t} PROPERTIES DISABLED TRUE)
    endif()
endforeach()
