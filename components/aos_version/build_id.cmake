# Writes aos_build_id.h with the git commit being built (aos_version.h).
# Runs at every build, not at configure time, so a new commit is never
# missed; the header is rewritten only when the build id changes, so an
# unchanged tree recompiles nothing.
#
#   cmake -DREPO=<repository> -DOUT=<header> -P build_id.cmake
find_package(Git QUIET)
set(id "unknown")
if(GIT_FOUND)
    # The commit alone: --exclude=* ignores every tag, so a tag never turns
    # the build id into a version (the version is version.txt's).
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${REPO}" describe --always --dirty --abbrev=8 --exclude=*
        OUTPUT_VARIABLE out
        RESULT_VARIABLE rc
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(rc EQUAL 0 AND out MATCHES "^[0-9a-f]+(-dirty)?$")
        set(id "${out}")
    endif()
endif()
file(WRITE "${OUT}.tmp"
    "/* GENERATED at build time by components/aos_version/build_id.cmake. */\n"
    "#pragma once\n"
    "#define AOS_BUILD_ID \"${id}\"\n")
configure_file("${OUT}.tmp" "${OUT}" COPYONLY)
file(REMOVE "${OUT}.tmp")
