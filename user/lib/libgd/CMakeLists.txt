# --------------------------------------------------------------------------
# libgd: graphics device access
#

serena_add_library(libgd
    PUBLIC_INCLUDES h
    PRIVATE_INCLUDES src
    LINK libc
)

serena_add_package(libgd DIR src)
