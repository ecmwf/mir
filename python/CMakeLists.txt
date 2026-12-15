# SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
# SPDX-License-Identifier: Apache-2.0

# Cython, as run by this Python (below)
execute_process(
    COMMAND ${Python3_EXECUTABLE} -m cython --version
    RESULT_VARIABLE _cython_result
    OUTPUT_VARIABLE _cython_version
    ERROR_VARIABLE _cython_version
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_STRIP_TRAILING_WHITESPACE
)
if(NOT _cython_result EQUAL 0)
    message(FATAL_ERROR "Feature PYTHON requires Cython for ${Python3_EXECUTABLE}: ${_cython_version}")
endif()
message(STATUS "Found ${_cython_version} for ${Python3_EXECUTABLE}")

# Install destination: prefix-relative site-packages
execute_process(
    COMMAND ${Python3_EXECUTABLE} -c "import sysconfig; print(sysconfig.get_path('platlib', vars={'platbase': '${CMAKE_INSTALL_PREFIX}', 'base': '${CMAKE_INSTALL_PREFIX}'}))"
    OUTPUT_VARIABLE _python_sitearch
    OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY
)

set(_src ${CMAKE_CURRENT_SOURCE_DIR}/mir/src/_mir)
set(PYTHONEXT_INSTALL_DIR ${_python_sitearch} CACHE PATH "Install directory for Python extensions")
set(_cython_flags
    --cplus
    --directive language_level=3
    --directive c_string_type=unicode
    --directive c_string_encoding=utf8
)

# ---- mir._mir ----
set(_mir_cpp ${CMAKE_CURRENT_BINARY_DIR}/_mir.cpp)

add_custom_command(
    OUTPUT ${_mir_cpp}
    COMMAND
        ${Python3_EXECUTABLE} -m cython
        ${_cython_flags}
        -I ${_src}
        ${_src}/_mir.pyx
        -o ${_mir_cpp}
    DEPENDS
        ${_src}/_mir.pyx
        ${_src}/mir_defs.pxd
        ${_src}/eckit_defs.pxd
        ${_src}/std_defs.pxd
    COMMENT "Cythonizing _mir.pyx"
    VERBATIM
)

Python3_add_library(_mir MODULE WITH_SOABI
    ${_mir_cpp}
    ${_src}/mir/appendix.cc
    ${_src}/mir/input/ArrayInput.cc
    ${_src}/mir/input/PyGribInput.cc
    ${_src}/mir/output/PyGribOutput.cc
)

target_include_directories(_mir PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src ${_src})
target_link_libraries(_mir PRIVATE mir Python3::NumPy)
target_compile_definitions(_mir PRIVATE NPY_NO_DEPRECATED_API=NPY_1_7_API_VERSION)

# ---- mir._mir_interpolation, mir._mir_action ----
foreach(_module _mir_interpolation _mir_action)
    set(_module_cpp ${CMAKE_CURRENT_BINARY_DIR}/${_module}.cpp)

    add_custom_command(
        OUTPUT ${_module_cpp}
        COMMAND
            ${Python3_EXECUTABLE} -m cython
            ${_cython_flags}
            -I ${_src}
            ${_src}/${_module}.pyx
            -o ${_module_cpp}
        DEPENDS
            ${_src}/${_module}.pyx
            ${_src}/mir_defs.pxd
            ${_src}/eckit_defs.pxd
            ${_src}/std_defs.pxd
        COMMENT "Cythonizing ${_module}.pyx"
        VERBATIM
    )

    Python3_add_library(${_module} MODULE WITH_SOABI ${_module_cpp})

    target_include_directories(${_module} PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src ${_src})
    target_link_libraries(${_module} PRIVATE mir)

    install(TARGETS ${_module} DESTINATION ${PYTHONEXT_INSTALL_DIR}/mir COMPONENT python)
endforeach()

install(TARGETS _mir          DESTINATION ${PYTHONEXT_INSTALL_DIR}/mir COMPONENT python)
install(DIRECTORY mir/src/mir/ DESTINATION ${PYTHONEXT_INSTALL_DIR}/mir COMPONENT python FILES_MATCHING PATTERN "*.py" PATTERN "*.yaml")

file(GLOB _tools RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} mir/src/mir/tools/*.py)
foreach(_tool IN LISTS _tools)
    get_filename_component(_tool_we ${_tool} NAME_WE)
    if(_tool_we STREQUAL "__init__")
        continue()
    endif()
    string(REPLACE "_" "-" _tool_we ${_tool_we})
    install(PROGRAMS ${_tool} DESTINATION bin RENAME mir-${_tool_we} COMPONENT python)
endforeach()
