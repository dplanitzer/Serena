# SPDX-License-Identifier: MIT
#
# Copyright (c) 2026 Dietmar Planitzer
#

# --------------------------------------------------------------------------
# Sets SERENA_HOST_NAME to the name of the host tools folder in the SDK 'bin'
# folder: <cpu>-<os>, e.g. x86_64-windows, arm64-macos or x86_64-linux.
#

if(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64|x64)$")
    set(_serena_host_cpu x86_64)
elseif(CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(arm64|ARM64|aarch64)$")
    set(_serena_host_cpu arm64)
else()
    string(TOLOWER "${CMAKE_HOST_SYSTEM_PROCESSOR}" _serena_host_cpu)
endif()
if(CMAKE_HOST_WIN32)
    set(_serena_host_os windows)
elseif(CMAKE_HOST_APPLE)
    set(_serena_host_os macos)
else()
    string(TOLOWER "${CMAKE_HOST_SYSTEM_NAME}" _serena_host_os)
endif()
set(SERENA_HOST_NAME "${_serena_host_cpu}-${_serena_host_os}")
