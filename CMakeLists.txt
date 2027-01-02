# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Builds Serena OS with the vbcc tool chain.
#
# Configure and build with the presets in CMakePresets.json, e.g.:
#   cmake --preset release
#   cmake --build --preset release
#
# Expects that:
# - the environment variable 'VBCC' points to the vbcc tool chain directory
#   and that the vbcc 'bin' folder is listed in the PATH environment variable.
# - the Serena host tools have been built (see tools/README.md).
#
# The intermediate files go into build/<config>/objs and the final products
# into build/<config>/product, where <config> is 'release' or 'debug'.
#

cmake_minimum_required(VERSION 3.21)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

if(NOT CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/cmake/toolchain-vbcc-m68k.cmake" CACHE FILEPATH "Toolchain file")
endif()

project(Serena LANGUAGES C VASM)


# --------------------------------------------------------------------------
# Build Configuration
#
# Supported build configs:
# 'Release'  compile with optimizations turned on and do not generate debug info
# 'Debug'    compile without optimizations and generate debug info
#

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (Release or Debug)" FORCE)
endif()
set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS Release Debug)

if(NOT CMAKE_BUILD_TYPE MATCHES "^(Release|Debug)$")
    message(FATAL_ERROR "Unsupported build type '${CMAKE_BUILD_TYPE}'. Use Release or Debug.")
endif()


# --------------------------------------------------------------------------
# Common Directories
#

set(SERENA_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(SERENA_KERNEL_DIR "${SERENA_ROOT_DIR}/kern")
set(SERENA_KERNEL_HEADERS_DIR "${SERENA_KERNEL_DIR}/h")
set(SERENA_USER_DIR "${SERENA_ROOT_DIR}/user")
set(SERENA_USER_LIB_DIR "${SERENA_USER_DIR}/lib")

cmake_path(GET CMAKE_BINARY_DIR PARENT_PATH _serena_config_dir)
set(SERENA_PRODUCT_DIR "${_serena_config_dir}/product" CACHE PATH "Directory where the final products are placed")
set(SERENA_PRODUCT_LIB_DIR "${SERENA_PRODUCT_DIR}/lib")
set(SERENA_PRODUCT_CMD_DIR "${SERENA_PRODUCT_DIR}/cmd")
set(SERENA_PRODUCT_DEMO_DIR "${SERENA_PRODUCT_DIR}/demo")
set(SERENA_SDK_DIR "${SERENA_PRODUCT_DIR}/serena-sdk")


# --------------------------------------------------------------------------
# Boot Disk
#

set(SERENA_BOOT_DISK_FILE "${SERENA_PRODUCT_DIR}/boot_disk.adf")

# Where serena_add_command(), serena_add_demo() and serena_add_test() put
# programs on the boot disk
set(SERENA_BOOT_DISK_CMD_DIR "/System/Commands/")
set(SERENA_BOOT_DISK_USER_DIR "/Users/admin/")
set(SERENA_BOOT_DISK_USER_ID "1000:1000")


# --------------------------------------------------------------------------
# Components
#

include(SerenaFunctions)

add_subdirectory(user/lib/libc)
add_subdirectory(user/lib/libm)
add_subdirectory(user/lib/libclap)
add_subdirectory(user/lib/libdispatch)
add_subdirectory(user/lib/libflowterm)
add_subdirectory(user/lib/libgd)
add_subdirectory(user/lib/libreadline)

add_subdirectory(kern)
add_subdirectory(kern/bootblock)

add_subdirectory(user/cmd/bin)
add_subdirectory(user/cmd/consoled)
add_subdirectory(user/cmd/disk)
add_subdirectory(user/cmd/shell)
add_subdirectory(user/cmd/status)
add_subdirectory(user/cmd/systemd)

add_subdirectory(user/demo/hellodispatch)
add_subdirectory(user/demo/snake)

add_subdirectory(user/lib/libc/test)
add_subdirectory(user/lib/libclap/test)
add_subdirectory(user/lib/libdispatch/test)
add_subdirectory(user/lib/libflowterm/test)
add_subdirectory(user/lib/libgd/test)
add_subdirectory(user/lib/libm/test)
add_subdirectory(user/lib/libreadline/test)


# --------------------------------------------------------------------------
# Boot Disk Contents
#
# Commands, demos and tests add themselves (see serena_add_command() etc.)
#

serena_boot_disk_makedir(/System/Commands)
serena_boot_disk_makedir(/dev MODE rwxr-xr-x)
serena_boot_disk_makedir(/tty MODE rwxr-xr-x)
serena_boot_disk_makedir(/tmp MODE rwxrwxrwx)
serena_boot_disk_makedir(/Users MODE rwxr-xr-x)
serena_boot_disk_makedir(/Volumes MODE rwxrwxrwx)
serena_boot_disk_makedir(/Volumes/FD1 MODE rwxrwxrwx)
serena_boot_disk_makedir(/Users/admin MODE rwxr-x--- OWNER ${SERENA_BOOT_DISK_USER_ID})

foreach(_serena_script fibonacci.sh helloworld.sh prime.sh while.sh)
    serena_boot_disk_push("${SERENA_USER_DIR}/demo/${_serena_script}"
        DEST "${SERENA_BOOT_DISK_USER_DIR}"
        MODE rwxr-x---
        OWNER ${SERENA_BOOT_DISK_USER_ID}
    )
endforeach()

serena_boot_disk_push("${SERENA_USER_DIR}/cmd/shell/test/shell_tests.sh"
    DEST "${SERENA_BOOT_DISK_USER_DIR}"
    MODE rwxr-x---
    OWNER ${SERENA_BOOT_DISK_USER_ID}
)


# --------------------------------------------------------------------------
# Boot Disk Image
#
# The boot disk is a 3.5" HD floppy disk (1760KB).
#
# The kernel is copied first because it has to be stored in consecutive blocks.
#
# The diskimage commands are written to a script. That way the commands do
# not run into the command line length limit of the Windows shell.
#

get_property(_serena_boot_disk_dirs GLOBAL PROPERTY SERENA_BOOT_DISK_DIRS)
get_property(_serena_boot_disk_files GLOBAL PROPERTY SERENA_BOOT_DISK_FILES)
get_property(_serena_boot_disk_depends GLOBAL PROPERTY SERENA_BOOT_DISK_DEPENDS)
get_property(_serena_boot_block_file GLOBAL PROPERTY SERENA_BOOT_BLOCK_FILE)
list(JOIN _serena_boot_disk_dirs "\n" _serena_boot_disk_dirs)
list(JOIN _serena_boot_disk_files "\n" _serena_boot_disk_files)

set(SERENA_BOOT_DISK_SCRIPT "${CMAKE_BINARY_DIR}/MakeBootDisk.cmake")
file(GENERATE OUTPUT "${SERENA_BOOT_DISK_SCRIPT}" CONTENT
"# Generated by CMakeLists.txt. Do not edit.

set(DISKIMAGE [==[${SERENA_DISKIMAGE}]==])
set(DISK [==[${SERENA_BOOT_DISK_FILE}]==])

function(di)
    execute_process(COMMAND \"\${DISKIMAGE}\" -d \"\${DISK}\" \${ARGN} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

di(create --force adf-hd)
di(format sefs -m=rwxr-xr-x --label [==[Serena FD]==] --boot-block [==[${_serena_boot_block_file}]==])

${_serena_boot_disk_dirs}

di(push --boot-file -m=rw-r--r-- [==[$<TARGET_FILE:kernel>]==] /System/kernel)

${_serena_boot_disk_files}
")

add_custom_command(
    OUTPUT "${SERENA_BOOT_DISK_FILE}"
    COMMAND "${CMAKE_COMMAND}" -P "${SERENA_BOOT_DISK_SCRIPT}"
    DEPENDS
        ${_serena_boot_disk_depends}
        bootblock
        "${_serena_boot_block_file}"
        kernel
        "${SERENA_BOOT_DISK_SCRIPT}"
        "${SERENA_DISKIMAGE}"
    COMMENT "Making boot disk"
    VERBATIM
)
add_custom_target(build-boot-dmg ALL DEPENDS "${SERENA_BOOT_DISK_FILE}")

add_custom_target(clean-boot-disk
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${SERENA_BOOT_DISK_FILE}"
    VERBATIM
)


# --------------------------------------------------------------------------
# ROM
#

set(SERENA_ROM_FILE "${SERENA_PRODUCT_DIR}/Serena.rom")

add_custom_command(
    OUTPUT "${SERENA_ROM_FILE}"
    COMMAND "${SERENA_MAKEROM}" "${SERENA_ROM_FILE}" "$<TARGET_FILE:kernel_rom>"
    DEPENDS kernel_rom "$<TARGET_FILE:kernel_rom>" "${SERENA_MAKEROM}"
    COMMENT "Making ROM"
    VERBATIM
)
add_custom_target(build-rom ALL DEPENDS "${SERENA_ROM_FILE}")

add_custom_target(clean-rom
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${SERENA_ROM_FILE}"
    VERBATIM
)
add_dependencies(clean-rom clean-kernel_rom)


# --------------------------------------------------------------------------
# SDK
#
# Not part of 'all'. Build it with the build-sdk target.
#

include(SerenaHostName)

find_program(SERENA_KEYMAP keymap HINTS "${SERENA_TOOLS_DIR}" NO_DEFAULT_PATH)
if(NOT SERENA_KEYMAP)
    message(FATAL_ERROR "The keymap host tool was not found in '${SERENA_TOOLS_DIR}'. Build the host tools first (see tools/README.md).")
endif()

get_property(_serena_sdk_libs GLOBAL PROPERTY SERENA_SDK_LIBRARIES)
get_property(_serena_sdk_header_dirs GLOBAL PROPERTY SERENA_SDK_HEADER_DIRS)
get_property(_serena_cstart_file GLOBAL PROPERTY SERENA_CSTART_FILE)
set(_serena_sdk_lib_files "")
foreach(_serena_lib IN LISTS _serena_sdk_libs)
    list(APPEND _serena_sdk_lib_files "$<TARGET_FILE:${_serena_lib}>")
endforeach()
list(APPEND _serena_sdk_lib_files "${_serena_cstart_file}")

macro(_serena_cmake_list var)
    set(_serena_cmake_list_out "")
    foreach(_serena_item IN LISTS ${var})
        string(APPEND _serena_cmake_list_out "\n    [==[${_serena_item}]==]")
    endforeach()
endmacro()

set(_serena_sdk_config_content "# Generated by CMakeLists.txt. Do not edit.\n\n")
string(APPEND _serena_sdk_config_content "set(SDK_DIR [==[${SERENA_SDK_DIR}]==])\n")
string(APPEND _serena_sdk_config_content "set(SDK_HOST_NAME [==[${SERENA_HOST_NAME}]==])\n")
foreach(_serena_var IN ITEMS SDK_DOC_FILES SDK_HOST_TOOLS SDK_CONF_FILES SDK_CMAKE_FILES SDK_EXAMPLE_DIRS SDK_EXAMPLE_PROJECTS_DIR SDK_HEADER_DIRS SDK_KERNEL_DIRS SDK_LIB_FILES)
    if(_serena_var STREQUAL "SDK_DOC_FILES")
        set(_serena_values "${SERENA_ROOT_DIR}/sdk/README.md" "${SERENA_ROOT_DIR}/LICENSE")
    elseif(_serena_var STREQUAL "SDK_HOST_TOOLS")
        set(_serena_values "${SERENA_DISKIMAGE}" "${SERENA_LIBTOOL}" "${SERENA_KEYMAP}" "${SERENA_MAKEROM}")
    elseif(_serena_var STREQUAL "SDK_CONF_FILES")
        set(_serena_values
            "${SERENA_ROOT_DIR}/tools/etc/app.ld"
            "${SERENA_ROOT_DIR}/tools/etc/m68k-app-posix.vcfg"
            "${SERENA_ROOT_DIR}/tools/etc/m68k-app-windows.vcfg"
        )
    elseif(_serena_var STREQUAL "SDK_CMAKE_FILES")
        set(_serena_values
            "${SERENA_ROOT_DIR}/sdk/cmake/toolchain-serena.cmake"
            "${SERENA_ROOT_DIR}/sdk/cmake/SerenaSdk.cmake"
            "${SERENA_ROOT_DIR}/cmake/SerenaHostName.cmake"
            "${SERENA_ROOT_DIR}/cmake/VbccToolchain.cmake"
            "${SERENA_ROOT_DIR}/cmake/VbccRules.cmake"
            "${SERENA_ROOT_DIR}/cmake/vc-wrapper.cmake"
            "${SERENA_ROOT_DIR}/cmake/vasm-depfile.cmake"
            "${SERENA_ROOT_DIR}/cmake/CMakeDetermineVASMCompiler.cmake"
            "${SERENA_ROOT_DIR}/cmake/CMakeTestVASMCompiler.cmake"
            "${SERENA_ROOT_DIR}/cmake/CMakeVASMCompiler.cmake.in"
            "${SERENA_ROOT_DIR}/cmake/CMakeVASMInformation.cmake"
        )
    elseif(_serena_var STREQUAL "SDK_EXAMPLE_DIRS")
        set(_serena_values "${SERENA_USER_DIR}/demo/hellodispatch" "${SERENA_USER_DIR}/demo/snake")
    elseif(_serena_var STREQUAL "SDK_EXAMPLE_PROJECTS_DIR")
        set(_serena_values "${SERENA_ROOT_DIR}/sdk/example")
    elseif(_serena_var STREQUAL "SDK_HEADER_DIRS")
        set(_serena_values ${_serena_sdk_header_dirs})
    elseif(_serena_var STREQUAL "SDK_KERNEL_DIRS")
        set(_serena_values "${SERENA_KERNEL_HEADERS_DIR}/kpi" "${SERENA_KERNEL_HEADERS_DIR}/machine")
    else()
        set(_serena_values ${_serena_sdk_lib_files})
    endif()
    _serena_cmake_list(_serena_values)
    string(APPEND _serena_sdk_config_content "set(${_serena_var}${_serena_cmake_list_out}\n)\n")
endforeach()

set(SERENA_SDK_CONFIG "${CMAKE_BINARY_DIR}/SdkConfig.cmake")
file(GENERATE OUTPUT "${SERENA_SDK_CONFIG}" CONTENT "${_serena_sdk_config_content}")

add_custom_target(build-sdk
    COMMAND "${CMAKE_COMMAND}" "-DSERENA_SDK_CONFIG=${SERENA_SDK_CONFIG}" -P "${SERENA_ROOT_DIR}/cmake/MakeSdk.cmake"
    COMMENT "Making SDK"
    VERBATIM
)
add_dependencies(build-sdk build-all-libs libc_cstart_file)

add_custom_target(clean-sdk
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${SERENA_SDK_DIR}"
    VERBATIM
)

# The global 'clean' target removes the SDK too
set_property(DIRECTORY APPEND PROPERTY ADDITIONAL_CLEAN_FILES "${SERENA_SDK_DIR}")


# --------------------------------------------------------------------------
# Aggregate targets
#

get_property(_serena_user_libs GLOBAL PROPERTY SERENA_USER_LIBRARIES)
add_custom_target(build-all-libs)
if(_serena_user_libs)
    add_dependencies(build-all-libs ${_serena_user_libs})
endif()

get_property(_serena_commands GLOBAL PROPERTY SERENA_COMMANDS)
add_custom_target(build-all-cmds)
if(_serena_commands)
    add_dependencies(build-all-cmds ${_serena_commands})
endif()

get_property(_serena_demos GLOBAL PROPERTY SERENA_DEMOS)
add_custom_target(build-all-demos)
if(_serena_demos)
    add_dependencies(build-all-demos ${_serena_demos})
endif()
