# --------------------------------------------------------------------------
# libdispatch: dispatch queues for user space programs
#

serena_add_library(libdispatch
    PUBLIC_INCLUDES h
    PRIVATE_INCLUDES src
    LINK libc
)

serena_add_package(libdispatch DIR src)
