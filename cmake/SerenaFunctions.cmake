# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Helper functions for building Serena components with vbcc.
#
# A component (library, kernel, command) is made up of packages. A package is
# a directory of .c and .s files that is compiled into an OBJECT library and
# whose object files are added to the component in the order in which the
# packages are declared.
#
# Flavors select the vc configuration file and compiler settings:
#   USER    user space libraries and programs
#   LIBSC   libsc: the kernel-safe subset of libc that is linked into the kernel
#   KERNEL  the kernel
#


# --------------------------------------------------------------------------
# serena_apply_flavor(<target> <flavor>)
#
# Applies the compiler and assembler settings of <flavor> to <target>. Must be
# called before any other compile options are added to the target so that
# the vc configuration file option comes first.
#
function(serena_apply_flavor target flavor)
    set(c "$<COMPILE_LANGUAGE:C>")
    set(asm "$<COMPILE_LANGUAGE:VASM>")
    set(debug "$<CONFIG:Debug>")

    if(flavor STREQUAL "USER")
        set(vc_config "${SERENA_VC_CONFIG_APP}")
        set(c_options -fpu=68881)
        set(c_defines _OPEN_SYS_ITOA_EXT=1)
        set(asm_options "")
    elseif(flavor STREQUAL "LIBSC")
        set(vc_config "${SERENA_VC_CONFIG_KERN}")
        set(c_options "")
        set(c_defines "")
        set(asm_options "")
    elseif(flavor STREQUAL "KERNEL")
        set(vc_config "${SERENA_VC_CONFIG_KERN}")
        set(c_options "-dontwarn=51$<COMMA>148$<COMMA>208")
        set(c_defines __TRY_BANG_LOD=1 __KERNEL__=1 __IOGPBUS__=2)
        set(asm_options -nowarn=62)
    else()
        message(FATAL_ERROR "${target}: unknown flavor '${flavor}'")
    endif()

    list(PREPEND c_options "+${vc_config}" -c99 -cpp-comments)
    list(PREPEND c_defines DEBUG=1 TARGET_CPU_68020=1 MACHINE_AMIGA _POSIX_SOURCE=1 __ASSERT_LOD=1)
    list(PREPEND asm_options -Felf -quiet -nosym -spaces -m68060 -DTARGET_CPU_68020 -DMACHINE_AMIGA)

    # Note that debug builds do not use -g: the debug info would be stripped by
    # vlink -s anyway and vlink fails with error 53 if it strips the debug
    # sections of object files compiled with -g.
    target_compile_options(${target} PRIVATE
        "$<${c}:${c_options}>"
        "$<$<AND:${c},${debug}>:-O0>"
        "$<$<AND:${c},$<NOT:${debug}>>:-O3;-size>"
        "$<${asm}:${asm_options}>"
    )
    target_compile_definitions(${target} PRIVATE "$<${c}:${c_defines}>")
endfunction()


# --------------------------------------------------------------------------
# Internal: makes all paths in the list variable <var> absolute relative to
# the current source directory.
#
macro(_serena_absolute_paths var)
    set(_serena_abs_paths "")
    foreach(_serena_path IN LISTS ${var})
        cmake_path(ABSOLUTE_PATH _serena_path BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE)
        list(APPEND _serena_abs_paths "${_serena_path}")
    endforeach()
    set(${var} ${_serena_abs_paths})
endmacro()


# --------------------------------------------------------------------------
# Internal: adds a clean-<target> target that removes the files and
# directories listed in the SERENA_CLEAN_FILES property of <target>.
#
function(_serena_add_clean_target target)
    add_custom_target(clean-${target}
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "$<TARGET_PROPERTY:${target},SERENA_CLEAN_FILES>"
        COMMAND_EXPAND_LISTS
        VERBATIM
    )
endfunction()


# --------------------------------------------------------------------------
# serena_add_library(<name>
#     [FLAVOR USER|LIBSC]           default: USER
#     [OUTPUT_NAME <file name>]     default: <name> (".a" is appended)
#     [PUBLIC_INCLUDES <dir>...]    include dirs of the library and its users
#     [PRIVATE_INCLUDES <dir>...]   include dirs of the library only
#     [DEFINES <define>...]         C preprocessor defines of all packages
#     [C_OPTIONS <option>...]       compiler options of all packages
#     [LINK <library>...]           libraries this library depends on
#     [SDK_HEADERS <dir>...]        default: h (if it exists)
#     [NO_SDK])                     leave the library out of the SDK
#
# Declares a static library that is stored in the product 'lib' folder. Add
# its sources with serena_add_package(). Also defines the target
# clean-<name>. USER libraries are built by build-all-libs.
#
# USER libraries are part of the SDK unless NO_SDK is given. The contents of
# the SDK_HEADERS dirs are copied to the SDK 'include' folder (except the
# OS-private __*.h files).
#
function(serena_add_library name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "NO_SDK" "FLAVOR;OUTPUT_NAME" "PUBLIC_INCLUDES;PRIVATE_INCLUDES;DEFINES;C_OPTIONS;LINK;SDK_HEADERS")

    if(NOT arg_FLAVOR)
        set(arg_FLAVOR USER)
    endif()
    if(NOT arg_OUTPUT_NAME)
        set(arg_OUTPUT_NAME "${name}")
    endif()
    _serena_absolute_paths(arg_PUBLIC_INCLUDES)
    _serena_absolute_paths(arg_PRIVATE_INCLUDES)

    add_library(${name} STATIC)
    set_target_properties(${name} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${arg_OUTPUT_NAME}"
        SUFFIX ".a"
        LINKER_LANGUAGE C
        ARCHIVE_OUTPUT_DIRECTORY "${SERENA_PRODUCT_LIB_DIR}"
        SERENA_FLAVOR "${arg_FLAVOR}"
        SERENA_PUBLIC_INCLUDES "${arg_PUBLIC_INCLUDES}"
        SERENA_PRIVATE_INCLUDES "${arg_PRIVATE_INCLUDES}"
        SERENA_DEFINES "${arg_DEFINES}"
        SERENA_C_OPTIONS "${arg_C_OPTIONS}"
        SERENA_LINK "${arg_LINK}"
        SERENA_CLEAN_FILES "${SERENA_PRODUCT_LIB_DIR}/${arg_OUTPUT_NAME}.a"
    )
    target_include_directories(${name} INTERFACE ${arg_PUBLIC_INCLUDES})
    if(arg_LINK)
        target_link_libraries(${name} PUBLIC ${arg_LINK})
    endif()

    _serena_add_clean_target(${name})

    if(arg_FLAVOR STREQUAL "USER")
        set_property(GLOBAL APPEND PROPERTY SERENA_USER_LIBRARIES ${name})

        if(NOT arg_NO_SDK)
            if(NOT arg_SDK_HEADERS AND IS_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/h")
                set(arg_SDK_HEADERS h)
            endif()
            _serena_absolute_paths(arg_SDK_HEADERS)
            set_property(GLOBAL APPEND PROPERTY SERENA_SDK_LIBRARIES ${name})
            set_property(GLOBAL APPEND PROPERTY SERENA_SDK_HEADER_DIRS ${arg_SDK_HEADERS})
        endif()
    endif()
endfunction()


# --------------------------------------------------------------------------
# serena_add_kernel(<name>
#     OUTPUT_FILE <path>            the kernel binary
#     LINKER_SCRIPT <path>
#     [RELOCATABLE]                 create a relocatable GemDOS executable
#                                   instead of a raw binary
#     [MAP_FILE <path>]             vlink symbol map
#     [INCLUDES <dir>...]           include dirs of all kernel packages
#     [DEFINES <define>...]         C preprocessor and assembler defines of all
#                                   packages
#     [LINK <library>...])          libraries linked into the kernel
#
# Declares the kernel executable. Add its sources with serena_add_package().
# The packages are linked in the order in which they are declared. Also
# defines the target clean-<name>.
#
function(serena_add_kernel name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "RELOCATABLE" "OUTPUT_FILE;LINKER_SCRIPT;MAP_FILE" "INCLUDES;DEFINES;LINK")

    if(NOT arg_OUTPUT_FILE OR NOT arg_LINKER_SCRIPT)
        message(FATAL_ERROR "serena_add_kernel: OUTPUT_FILE and LINKER_SCRIPT are required")
    endif()
    _serena_absolute_paths(arg_INCLUDES)
    _serena_absolute_paths(arg_LINKER_SCRIPT)
    cmake_path(GET arg_OUTPUT_FILE PARENT_PATH output_dir)
    cmake_path(GET arg_OUTPUT_FILE STEM LAST_ONLY output_name)
    cmake_path(GET arg_OUTPUT_FILE EXTENSION LAST_ONLY output_suffix)
    list(TRANSFORM arg_DEFINES PREPEND "-D" OUTPUT_VARIABLE asm_options)
    if(arg_RELOCATABLE)
        set(output_format -bataritos)
    else()
        set(output_format -brawbin1)
    endif()

    add_executable(${name})
    set_target_properties(${name} PROPERTIES
        OUTPUT_NAME "${output_name}"
        SUFFIX "${output_suffix}"
        LINKER_LANGUAGE C
        RUNTIME_OUTPUT_DIRECTORY "${output_dir}"
        LINK_DEPENDS "${arg_LINKER_SCRIPT}"
        SERENA_FLAVOR KERNEL
        SERENA_PUBLIC_INCLUDES ""
        SERENA_PRIVATE_INCLUDES "${arg_INCLUDES}"
        SERENA_DEFINES "${arg_DEFINES}"
        SERENA_C_OPTIONS ""
        SERENA_ASM_OPTIONS "${asm_options}"
        SERENA_LINK "${arg_LINK}"
        SERENA_CLEAN_FILES "${arg_OUTPUT_FILE}"
    )

    target_link_options(${name} PRIVATE ${output_format} -T "${arg_LINKER_SCRIPT}" -nowarn=22 -s)
    if(arg_MAP_FILE)
        target_link_options(${name} PRIVATE "-M${arg_MAP_FILE}")
        set_property(TARGET ${name} APPEND PROPERTY SERENA_CLEAN_FILES "${arg_MAP_FILE}")
        set_property(TARGET ${name} APPEND PROPERTY ADDITIONAL_CLEAN_FILES "${arg_MAP_FILE}")
    endif()
    if(arg_LINK)
        target_link_libraries(${name} PRIVATE ${arg_LINK})
    endif()

    _serena_add_clean_target(${name})
endfunction()


# --------------------------------------------------------------------------
# serena_add_command(<name> <program options>)
# serena_add_demo(<name> <program options>)
# serena_add_test(<name> <program options>)
#
# Program options:
#     [OUTPUT_NAME <file name>]     default: <name>
#     [PACKAGES <dir>...]           source directories, default: "."
#     [FILES <file>...]             build from just these files of the current
#                                   directory instead of PACKAGES
#     [INCLUDES <dir>...]           include dirs of all packages
#     [DEFINES <define>...]         C preprocessor defines of all packages
#     [C_OPTIONS <option>...]       compiler options of all packages
#     [LINK <library>...]           libraries (libc is always linked last)
#     [DISK <disk>]                 BOOT, EXTRAS, TESTS or NONE: the disk that gets
#                                   the program. Default: BOOT for commands and
#                                   demos and TESTS for tests
#
# Declares a user space program that is linked with _cstart.o and libc.
# Commands are stored in the product 'cmd' folder and built by
# build-all-cmds. Demos and tests are stored in the product 'demo' folder and
# built by build-all-demos. Also defines the target clean-<name>. More
# packages may be added with serena_add_package().
#
# Commands are copied to ${SERENA_BOOT_DISK_CMD_DIR} and demos to
# ${SERENA_BOOT_DISK_USER_DIR} on the boot disk. The programs on the other
# disks are in the root directory.
#
function(serena_add_command name)
    _serena_add_program(${name} COMMAND ${ARGN})
endfunction()

function(serena_add_demo name)
    _serena_add_program(${name} DEMO ${ARGN})
endfunction()

function(serena_add_test name)
    _serena_add_program(${name} TEST ${ARGN})
endfunction()

function(_serena_add_program name kind)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "OUTPUT_NAME;DISK" "PACKAGES;FILES;INCLUDES;DEFINES;C_OPTIONS;LINK")

    if(NOT arg_OUTPUT_NAME)
        set(arg_OUTPUT_NAME "${name}")
    endif()
    if(kind STREQUAL "COMMAND")
        set(output_dir "${SERENA_PRODUCT_CMD_DIR}")
        set(list_name SERENA_COMMANDS)
    else()
        set(output_dir "${SERENA_PRODUCT_DEMO_DIR}")
        set(list_name SERENA_DEMOS)
    endif()
    _serena_absolute_paths(arg_INCLUDES)

    # libc is always needed and has to come after all other libraries
    list(REMOVE_ITEM arg_LINK libc)
    list(APPEND arg_LINK libc)

    get_property(cstart_file GLOBAL PROPERTY SERENA_CSTART_FILE)
    set(app_ld "${SERENA_ROOT_DIR}/tools/etc/app.ld")

    add_executable(${name})
    set_target_properties(${name} PROPERTIES
        OUTPUT_NAME "${arg_OUTPUT_NAME}"
        SUFFIX ""
        LINKER_LANGUAGE C
        RUNTIME_OUTPUT_DIRECTORY "${output_dir}"
        LINK_DEPENDS "${app_ld};${cstart_file}"
        SERENA_FLAVOR USER
        SERENA_PUBLIC_INCLUDES ""
        SERENA_PRIVATE_INCLUDES "${arg_INCLUDES}"
        SERENA_DEFINES "${arg_DEFINES}"
        SERENA_C_OPTIONS "${arg_C_OPTIONS}"
        SERENA_LINK "${arg_LINK}"
        SERENA_CLEAN_FILES "${output_dir}/${arg_OUTPUT_NAME}"
    )

    # _cstart.o must be the first object file. The link options come before
    # the object files on the vlink command line.
    target_link_options(${name} PRIVATE -bataritos -T "${app_ld}" -s "${cstart_file}")

    # Symbol map. Turns a program offset from the kernel panic screen into a
    # function or variable name.
    set(map_file "${CMAKE_BINARY_DIR}/maps/${arg_OUTPUT_NAME}.map")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/maps")
    target_link_options(${name} PRIVATE "-M${map_file}")
    set_property(TARGET ${name} APPEND PROPERTY SERENA_CLEAN_FILES "${map_file}")
    set_property(TARGET ${name} APPEND PROPERTY ADDITIONAL_CLEAN_FILES "${map_file}")
    target_link_libraries(${name} PRIVATE ${arg_LINK})
    add_dependencies(${name} libc_cstart_file)

    if(arg_FILES)
        serena_add_package(${name} FILES ${arg_FILES})
    else()
        if(NOT arg_PACKAGES)
            set(arg_PACKAGES ".")
        endif()
        foreach(dir IN LISTS arg_PACKAGES)
            serena_add_package(${name} DIR "${dir}")
        endforeach()
    endif()

    _serena_add_clean_target(${name})
    set_property(GLOBAL APPEND PROPERTY ${list_name} ${name})

    if(NOT arg_DISK)
        if(kind STREQUAL "TEST")
            set(arg_DISK TESTS)
        else()
            set(arg_DISK BOOT)
        endif()
    endif()
    if(arg_DISK STREQUAL "NONE")
        return()
    endif()

    if(NOT arg_DISK STREQUAL "BOOT")
        set(dest "/")
    elseif(kind STREQUAL "COMMAND")
        set(dest "${SERENA_BOOT_DISK_CMD_DIR}")
    else()
        set(dest "${SERENA_BOOT_DISK_USER_DIR}")
    endif()
    if(kind STREQUAL "COMMAND")
        set(access MODE rwxr-xr-x)
    else()
        set(access MODE rwxr-x--- OWNER "${SERENA_BOOT_DISK_USER_ID}")
    endif()

    serena_disk_push(${arg_DISK} "$<TARGET_FILE:${name}>"
        DEST "${dest}"
        ${access}
        DEPENDS ${name}
    )
endfunction()


# --------------------------------------------------------------------------
# serena_disk_makedir(<disk> <path>
#     [MODE <mode>]                 e.g. rwxr-xr-x
#     [OWNER <uid:gid>])
#
# Creates the directory <path> (and its missing parents) on the disk <disk>
# (BOOT, EXTRAS or TESTS). Directories are created in the order of the calls and
# before any file is copied to the disk.
#
function(serena_disk_makedir disk path)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "MODE;OWNER" "")
    _serena_check_disk(${disk})

    set(args makedir -p)
    if(arg_MODE)
        list(APPEND args "-m=${arg_MODE}")
    endif()
    if(arg_OWNER)
        list(APPEND args "-o=${arg_OWNER}")
    endif()
    list(APPEND args "${path}")
    _serena_disk_command(SERENA_${disk}_DISK_DIRS ${args})
endfunction()


# --------------------------------------------------------------------------
# serena_disk_push(<disk> <file>
#     DEST <path>                   directory (ends with '/') or file path
#     [MODE <mode>]                 e.g. rwxr-x---
#     [OWNER <uid:gid>]
#     [DEPENDS <target or file>...]  default: <file>
#
# Copies a file to the disk <disk> (BOOT, EXTRAS or TESTS). <file> may be a
# generator expression.
#
function(serena_disk_push disk file)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "DEST;MODE;OWNER" "DEPENDS")
    _serena_check_disk(${disk})

    if(NOT arg_DEST)
        message(FATAL_ERROR "serena_disk_push: DEST is missing")
    endif()
    if(NOT IS_ABSOLUTE "${file}" AND NOT file MATCHES "^\\$<")
        set(file "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
    endif()

    set(args push)
    if(arg_MODE)
        list(APPEND args "-m=${arg_MODE}")
    endif()
    if(arg_OWNER)
        list(APPEND args "-o=${arg_OWNER}")
    endif()
    list(APPEND args "${file}" "${arg_DEST}")
    _serena_disk_command(SERENA_${disk}_DISK_FILES ${args})

    if(arg_DEPENDS)
        set_property(GLOBAL APPEND PROPERTY SERENA_${disk}_DISK_DEPENDS ${arg_DEPENDS})
    else()
        set_property(GLOBAL APPEND PROPERTY SERENA_${disk}_DISK_DEPENDS "${file}")
    endif()
endfunction()


# --------------------------------------------------------------------------
# serena_add_disk_image(<disk>
#     LABEL <label>                 name of the volume
#     [BOOT_BLOCK <file>]           makes the disk bootable
#     [KERNEL <target>]             kernel that the boot block loads
#     [DEPENDS <target or file>...])
#
# Makes the disk image ${SERENA_<disk>_DISK_FILE} of the type
# ${SERENA_DISK_TYPE} with everything that was added to <disk>. Has to be called
# after the last serena_disk_push(). Defines the targets build-<disk>-dmg and
# clean-<disk>-disk (with <disk> in lower case).
#
# The kernel is copied first because it has to be stored in consecutive blocks.
#
# The diskimage commands are written to a script. That way the commands do
# not run into the command line length limit of the Windows shell.
#
function(serena_add_disk_image disk)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LABEL;BOOT_BLOCK;KERNEL" "DEPENDS")
    _serena_check_disk(${disk})
    string(TOLOWER "${disk}" disk_name)

    get_property(dirs GLOBAL PROPERTY SERENA_${disk}_DISK_DIRS)
    get_property(files GLOBAL PROPERTY SERENA_${disk}_DISK_FILES)
    get_property(depends GLOBAL PROPERTY SERENA_${disk}_DISK_DEPENDS)
    list(JOIN dirs "\n" dirs)
    list(JOIN files "\n" files)

    set(format_args "")
    set(push_kernel "")
    if(arg_BOOT_BLOCK)
        set(format_args " --boot-block [==[${arg_BOOT_BLOCK}]==]")
        list(APPEND depends "${arg_BOOT_BLOCK}")
    endif()
    if(arg_KERNEL)
        set(push_kernel "di(push --boot-file -m=rw-r--r-- [==[$<TARGET_FILE:${arg_KERNEL}>]==] /System/kernel)")
        list(APPEND depends ${arg_KERNEL})
    endif()

    set(disk_file "${SERENA_${disk}_DISK_FILE}")
    set(script "${CMAKE_BINARY_DIR}/make_${disk_name}_disk.cmake")
    file(GENERATE OUTPUT "${script}" CONTENT
"# Generated by serena_add_disk_image(). Do not edit.

set(DISKIMAGE [==[${SERENA_DISKIMAGE}]==])
set(DISK [==[${disk_file}]==])

function(di)
    execute_process(COMMAND \"\${DISKIMAGE}\" -d \"\${DISK}\" \${ARGN} COMMAND_ERROR_IS_FATAL ANY)
endfunction()

di(create --force ${SERENA_DISK_TYPE})
di(format sefs -m=rwxr-xr-x --label [==[${arg_LABEL}]==]${format_args})

${dirs}

${push_kernel}

${files}
")

    add_custom_command(
        OUTPUT "${disk_file}"
        COMMAND "${CMAKE_COMMAND}" -P "${script}"
        DEPENDS ${depends} ${arg_DEPENDS} "${script}" "${SERENA_DISKIMAGE}"
        COMMENT "Making ${disk_name} disk"
        VERBATIM
    )
    add_custom_target(build-${disk_name}-dmg ALL DEPENDS "${disk_file}")

    add_custom_target(clean-${disk_name}-disk
        COMMAND "${CMAKE_COMMAND}" -E rm -f "${disk_file}"
        VERBATIM
    )
endfunction()


function(_serena_check_disk disk)
    if(NOT disk MATCHES "^(BOOT|EXTRAS|TESTS)$")
        message(FATAL_ERROR "Unknown disk '${disk}'. Use BOOT, EXTRAS or TESTS.")
    endif()
endfunction()


# Appends one 'diskimage' command to the global property <list>. The commands
# end up in the script of the disk image, where di() runs them.
function(_serena_disk_command list)
    set(line "di(")
    foreach(arg IN LISTS ARGN)
        string(APPEND line " [==[${arg}]==]")
    endforeach()
    string(APPEND line " )")
    set_property(GLOBAL APPEND PROPERTY ${list} "${line}")
endfunction()


# --------------------------------------------------------------------------
# serena_add_package(<owner>
#     [DIR <dir>]               source directory, default: current directory
#     [FILES <file>...]         only these files (relative to DIR) instead
#                               of all *.c and *.s files in DIR
#     [EXCLUDE <file>...]       files (relative to DIR) to leave out
#     [DEFINES <define>...]     additional C preprocessor defines
#     [INCLUDES <dir>...]       additional include dirs
#     [C_OPTIONS <option>...]   additional compiler options
#     [ASM_OPTIONS <option>...] additional assembler options
#     [NAME <target name>])     default: <owner>_<DIR>
#
# Compiles the sources of a package with the flavor, include dirs, defines,
# compiler and assembler options of <owner> and adds the object files to <owner>.
# The include dirs are: the public and private include dirs of <owner>, INCLUDES
# and DIR.
#
function(serena_add_package owner)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "DIR;NAME" "FILES;EXCLUDE;DEFINES;INCLUDES;C_OPTIONS;ASM_OPTIONS")

    if(NOT arg_DIR)
        set(arg_DIR ".")
    endif()
    cmake_path(ABSOLUTE_PATH arg_DIR BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" NORMALIZE OUTPUT_VARIABLE dir)
    string(REGEX REPLACE "/$" "" dir "${dir}")
    _serena_absolute_paths(arg_INCLUDES)

    if(arg_FILES)
        list(TRANSFORM arg_FILES PREPEND "${dir}/" OUTPUT_VARIABLE sources)
    else()
        # C files first, then assembly files (same order as the old makefiles)
        file(GLOB c_sources CONFIGURE_DEPENDS "${dir}/*.c")
        file(GLOB asm_sources CONFIGURE_DEPENDS "${dir}/*.s")
        set(sources ${c_sources} ${asm_sources})
    endif()
    foreach(file IN LISTS arg_EXCLUDE)
        list(REMOVE_ITEM sources "${dir}/${file}")
    endforeach()

    if(NOT sources)
        message(WARNING "${owner}: package '${arg_DIR}' has no sources")
        return()
    endif()

    if(NOT arg_NAME)
        file(RELATIVE_PATH rel_dir "${CMAKE_CURRENT_SOURCE_DIR}" "${dir}")
        if(rel_dir STREQUAL "")
            set(rel_dir "main")
        endif()
        string(MAKE_C_IDENTIFIER "${owner}_${rel_dir}" arg_NAME)
    endif()

    get_target_property(flavor ${owner} SERENA_FLAVOR)
    get_target_property(public_includes ${owner} SERENA_PUBLIC_INCLUDES)
    get_target_property(private_includes ${owner} SERENA_PRIVATE_INCLUDES)
    get_target_property(owner_defines ${owner} SERENA_DEFINES)
    get_target_property(owner_c_options ${owner} SERENA_C_OPTIONS)
    get_target_property(owner_asm_options ${owner} SERENA_ASM_OPTIONS)
    get_target_property(link ${owner} SERENA_LINK)

    foreach(var public_includes private_includes owner_defines owner_c_options owner_asm_options link)
        if("${${var}}" MATCHES "-NOTFOUND$")
            set(${var} "")
        endif()
    endforeach()

    set(defines ${owner_defines} ${arg_DEFINES})
    set(c_options ${owner_c_options} ${arg_C_OPTIONS})
    set(asm_options ${owner_asm_options} ${arg_ASM_OPTIONS})

    add_library(${arg_NAME} OBJECT ${sources})
    serena_apply_flavor(${arg_NAME} ${flavor})
    target_include_directories(${arg_NAME} PRIVATE
        ${public_includes}
        ${arg_INCLUDES}
        ${private_includes}
        "${dir}"
    )
    if(defines)
        target_compile_definitions(${arg_NAME} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${defines}>")
    endif()
    if(c_options)
        target_compile_options(${arg_NAME} PRIVATE "$<$<COMPILE_LANGUAGE:C>:${c_options}>")
    endif()
    if(asm_options)
        target_compile_options(${arg_NAME} PRIVATE "$<$<COMPILE_LANGUAGE:VASM>:${asm_options}>")
    endif()
    if(link)
        # Only for the include dirs of the libraries
        target_link_libraries(${arg_NAME} PRIVATE ${link})
    endif()

    target_sources(${owner} PRIVATE $<TARGET_OBJECTS:${arg_NAME}>)
    set_property(TARGET ${owner} APPEND PROPERTY SERENA_CLEAN_FILES "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/${arg_NAME}.dir")
endfunction()
