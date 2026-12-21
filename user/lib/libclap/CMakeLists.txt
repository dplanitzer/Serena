# --------------------------------------------------------------------------
# libclap: command line argument parsing
#

serena_add_library(libclap
    PUBLIC_INCLUDES h
    PRIVATE_INCLUDES src
    LINK libc
)

serena_add_package(libclap DIR src)
