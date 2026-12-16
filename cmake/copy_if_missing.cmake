# Copies SRC to DST only if DST doesn't exist yet, so a rebuild never overwrites the
# config.ini you tuned next to the DLL. Usage: cmake -DSRC=... -DDST=... -P copy_if_missing.cmake
if(NOT EXISTS "${DST}")
    file(COPY_FILE "${SRC}" "${DST}")
    message(STATUS "copied ${SRC} -> ${DST}")
endif()
