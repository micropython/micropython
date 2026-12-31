# Top-level cmake file for building MicroPython on ESP32.
#
# Note for maintainers: Where possible, functionality should be put into
# esp32_common.cmake not this file. This is because this CMakeLists.txt file
# needs to be duplicated for out-of-tree builds, and can easily get out of date.

cmake_minimum_required(VERSION 3.16)

# Wrap this into a function to not pollute variables scope.
function(check_esp_idf_version_compatibility)
    # Extract the list of supported ESP-IDF versions from the port's README
    # file, parsing anything that looks like `v\d+\.\d+(\.\d+)?` in the block of
    # text between two "<!-- ESP-IDF-VERSIONS-DO-NOT-REMOVE -->" markdown
    # comments.

    set(SUPPORTED_SDK_VERSIONS)
    set(COLLECT_TEXT FALSE)
    file(STRINGS ${CMAKE_CURRENT_LIST_DIR}/README.md README)
    while(README)
        list(POP_FRONT README LINE)
        string(STRIP "${LINE}" LINE)
        if(LINE STREQUAL "<!-- ESP-IDF-VERSIONS-DO-NOT-REMOVE -->")
            if(COLLECT_TEXT)
                break()
            endif()
            set(COLLECT_TEXT TRUE)
        elseif(COLLECT_TEXT)
            # The only limitation here is that version numbers have to be
            # defined on a single line.  With some extra heuristics then lines
            # that may contain a partial version number could be spliced
            # together, but it's easier to just assume this is not needed.
            string(REGEX MATCHALL "v[0-9]+\.[0-9]+(\.[0-9]+)?" VERSIONS "${LINE}")
            foreach(VERSION ${VERSIONS})
                string(REPLACE "v" "" VERSION ${VERSION})
                # Remove duplicates, just in case the list needs to be printed.
                if(NOT ("${VERSION}" IN_LIST SUPPORTED_SDK_VERSIONS))
                    list(APPEND SUPPORTED_SDK_VERSIONS ${VERSION})
                endif()
            endforeach()
        endif()
    endwhile()

    # If no versions were collected and in maintainer mode, then stop the build
    # as something broke in the version extractor or the README.md file needs
    # further changes.  Non-maintainer builds will still proceed but will always
    # report that the SDK in use is not supported.
    if(NOT SUPPORTED_SDK_VERSIONS)
        if($ENV{MICROPY_MAINTAINER_BUILD})
            message(FATAL_ERROR "Failing build as the extracted supported ESP-IDF list is empty. Check the README.md file.")
        endif()
    endif()

    # ESP-IDF 5.3 (and probably 5.4 too) does not export this from outside CMake.
    if(NOT DEFINED $ENV{IDF_VERSION})
        include($ENV{IDF_PATH}/tools/cmake/version.cmake)
    endif()

    set(IS_SDK_VERSION_SUPPORTED FALSE)
    foreach(VERSION ${SUPPORTED_SDK_VERSIONS})
        if($ENV{IDF_VERSION} VERSION_EQUAL ${VERSION})
            set(IS_SDK_VERSION_SUPPORTED TRUE)
            break()
        endif()
    endforeach()

    if(NOT ${IS_SDK_VERSION_SUPPORTED})
        # Maintainer builds (CI or autobuild runs) should fail if this has
        # happened.
        if($ENV{MICROPY_MAINTAINER_BUILD})
            message(FATAL_ERROR "Failing build as ESP-IDF ($ENV{IDF_VERSION}) is not supported. Check that ESP-IDF version is correct.")
        else()
            list(SORT SUPPORTED_SDK_VERSIONS COMPARE NATURAL)
            list(JOIN SUPPORTED_SDK_VERSIONS ", " SUPPORTED_SDK_VERSIONS)
            message(WARNING "This version of ESP-IDF ($ENV{IDF_VERSION}) is not officially supported: the build may fail or you may experience unexpected behaviours at runtime.\nPlease re-build MicroPython with one of the supported ESP-IDF versions (shown below) before submitting an issue report.\nCurrently supported ESP-IDF versions:\n${SUPPORTED_SDK_VERSIONS}")
        endif()
    endif()
endfunction()

check_esp_idf_version_compatibility()

# Set the board if it's not already set.
if(NOT MICROPY_BOARD)
    set(MICROPY_BOARD ESP32_GENERIC)
endif()

# Set the board directory and check that it exists.
if(NOT MICROPY_BOARD_DIR)
    set(MICROPY_BOARD_DIR ${CMAKE_CURRENT_LIST_DIR}/boards/${MICROPY_BOARD})
endif()
if(NOT EXISTS ${MICROPY_BOARD_DIR}/mpconfigboard.cmake)
    message(FATAL_ERROR "Invalid MICROPY_BOARD specified: ${MICROPY_BOARD}")
endif()

# If a board variant is specified, check that it exists.
if(MICROPY_BOARD_VARIANT)
    if(NOT EXISTS ${MICROPY_BOARD_DIR}/mpconfigvariant_${MICROPY_BOARD_VARIANT}.cmake)
        message(FATAL_ERROR "Invalid MICROPY_BOARD_VARIANT specified: ${MICROPY_BOARD_VARIANT}")
    endif()
endif()

# Define the output sdkconfig so it goes in the build directory.
set(SDKCONFIG ${CMAKE_BINARY_DIR}/sdkconfig)

# Save the manifest file set from the cmake command line.
set(MICROPY_USER_FROZEN_MANIFEST ${MICROPY_FROZEN_MANIFEST})

# Include board config; this is expected to set (among other options):
# - SDKCONFIG_DEFAULTS
# - IDF_TARGET
include(${MICROPY_BOARD_DIR}/mpconfigboard.cmake)
if(NOT MICROPY_BOARD_VARIANT)
    include(${MICROPY_BOARD_DIR}/mpconfigvariant.cmake OPTIONAL)
else()
    include(${MICROPY_BOARD_DIR}/mpconfigvariant_${MICROPY_BOARD_VARIANT}.cmake)
endif()

# Set the frozen manifest file. Note if MICROPY_FROZEN_MANIFEST is set from the cmake
# command line, then it will override the default and any manifest set by the board.
if (MICROPY_USER_FROZEN_MANIFEST)
    set(MICROPY_FROZEN_MANIFEST ${MICROPY_USER_FROZEN_MANIFEST})
elseif (NOT MICROPY_FROZEN_MANIFEST)
    set(MICROPY_FROZEN_MANIFEST ${CMAKE_CURRENT_LIST_DIR}/boards/manifest.py)
endif()

# Concatenate all sdkconfig files into a combined one for the IDF to use.
file(WRITE ${CMAKE_BINARY_DIR}/sdkconfig.combined.in "")
foreach(SDKCONFIG_DEFAULT ${SDKCONFIG_DEFAULTS})
    file(READ ${SDKCONFIG_DEFAULT} CONTENTS)
    file(APPEND ${CMAKE_BINARY_DIR}/sdkconfig.combined.in "${CONTENTS}")
endforeach()
configure_file(${CMAKE_BINARY_DIR}/sdkconfig.combined.in ${CMAKE_BINARY_DIR}/sdkconfig.combined COPYONLY)
set(SDKCONFIG_DEFAULTS ${CMAKE_BINARY_DIR}/sdkconfig.combined)

# Include main IDF cmake file.
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Generate individual dependencies.lock files based on chip target
set(LOCKFILE_PATH lockfiles/dependencies.lock.${IDF_TARGET})
idf_build_set_property(DEPENDENCIES_LOCK ${LOCKFILE_PATH})

# Define the project.
project(micropython)

# mbedtls 4 (ESP-IDF v6+) moved the legacy symmetric-crypto headers (eg
# mbedtls/aes.h) into the tf-psa-crypto builtin driver include tree. The
# extmod crypto/hash modules still use the legacy API surface, so add that
# include path when it exists. On mbedtls 3 (ESP-IDF v5) this is a no-op.
idf_component_get_property(mbedtls_dir mbedtls COMPONENT_DIR)
set(mbedtls_builtin_inc "${mbedtls_dir}/mbedtls/tf-psa-crypto/drivers/builtin/include")
if(EXISTS "${mbedtls_builtin_inc}/mbedtls/private/aes.h")
    idf_component_get_property(mbedtls_lib mbedtls COMPONENT_LIB)
    target_include_directories(${mbedtls_lib} INTERFACE ${mbedtls_builtin_inc})
    message(STATUS "mbedtls 4.x detected: added private symmetric crypto include path")
endif()

# Check for lockfile changes and either warn or error depending on build type
message("Checking lockfile contents...")
execute_process(COMMAND git diff --exit-code ${LOCKFILE_PATH} WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
    RESULT_VARIABLE RES)
if (RES)
    # Maintainer builds (CI or autobuild runs) should fail if this has happened
    if($ENV{MICROPY_MAINTAINER_BUILD})
        message(FATAL_ERROR "Failing build as lockfile is dirty (see above). Check that ESP-IDF versions match.")
    else()
        message(WARNING "Component lockfile contents have changed (see above). This may be due to building with a different ESP-IDF version. Please mention this output if reporting an issue with MicroPython.")
    endif()
endif()
