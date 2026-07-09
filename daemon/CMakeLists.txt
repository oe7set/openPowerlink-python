################################################################################
# CMake file for the openPOWERLINK MN daemon (powerlinkd)
#
# Builds a headless Managing-Node daemon that links the complete direct-link MN
# library (liboplkmn) and mirrors the process image to POSIX shared memory.
#
# Prerequisite: the openPOWERLINK stack has been built and installed, i.e.
#   stack/lib/linux/<arch>/liboplkmn.a  exists in OPLK_BASE_DIR.
#
# Configure with:
#   cmake -B build -DOPLK_BASE_DIR=/path/to/openPOWERLINK_V2 [-DCMAKE_BUILD_TYPE=Release]
################################################################################

CMAKE_MINIMUM_REQUIRED(VERSION 3.5)
PROJECT(powerlinkd C)

IF(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    MESSAGE(FATAL_ERROR "powerlinkd targets Linux only.")
ENDIF()

IF(NOT CMAKE_BUILD_TYPE)
    SET(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
ENDIF()

################################################################################
# Locate the openPOWERLINK source/build tree
################################################################################
SET(OPLK_BASE_DIR "" CACHE PATH "Path to the openPOWERLINK_V2 root directory")

IF(NOT OPLK_BASE_DIR OR NOT EXISTS "${OPLK_BASE_DIR}/stack/include/oplk/oplk.h")
    MESSAGE(FATAL_ERROR
        "OPLK_BASE_DIR is not set or invalid.\n"
        "Pass -DOPLK_BASE_DIR=/path/to/openPOWERLINK_V2 (must contain stack/include/oplk/oplk.h).")
ENDIF()

# Mirror the directory layout that apps/common/cmake/options.cmake sets up.
SET(APPS_COMMON_DIR   ${OPLK_BASE_DIR}/apps/common)
SET(COMMON_SOURCE_DIR ${APPS_COMMON_DIR}/src)
SET(OBJDICT_DIR       ${APPS_COMMON_DIR}/objdicts)
SET(CONTRIB_SOURCE_DIR ${OPLK_BASE_DIR}/contrib)
SET(OPLK_INCLUDE_DIR  ${OPLK_BASE_DIR}/stack/include)
SET(TOOLS_DIR         ${OPLK_BASE_DIR}/tools)

STRING(TOLOWER "${CMAKE_SYSTEM_NAME}"      SYSTEM_NAME_DIR)
STRING(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" SYSTEM_PROCESSOR_DIR)

# Pull in the openPOWERLINK CMake helper modules.
SET(CMAKE_MODULE_PATH ${APPS_COMMON_DIR}/cmake ${CMAKE_MODULE_PATH})
INCLUDE(configure-linux)   # -> sets CFG_KERNEL_STACK_DIRECTLINK (default)
INCLUDE(findoplklib)
INCLUDE(linkoplklib)

################################################################################
# Select object dictionary + openPOWERLINK library
################################################################################
SET(OBJDICT CiA302-4_MN)
FIND_OPLK_LIBRARY("mn")

IF(NOT OPLKLIB AND NOT OPLKLIB_DEBUG)
    MESSAGE(FATAL_ERROR
        "openPOWERLINK MN library not found under "
        "${OPLK_BASE_DIR}/stack/lib/${SYSTEM_NAME_DIR}/${SYSTEM_PROCESSOR_DIR}.\n"
        "Build it first: cd stack/build/linux && cmake -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE} ../.. && make install")
ENDIF()

################################################################################
# Sources
################################################################################
SET(DAEMON_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/powerlinkd.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/app.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/event.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shm.c
    ${COMMON_SOURCE_DIR}/obdcreate/obdcreate.c
    ${OBJDICT_DIR}/${OBJDICT}/obdpi.c
    ${COMMON_SOURCE_DIR}/system/system-linux.c
    ${CONTRIB_SOURCE_DIR}/trace/trace-printf.c
    )

INCLUDE_DIRECTORIES(
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/config
    ${OPLK_INCLUDE_DIR}
    ${COMMON_SOURCE_DIR}
    ${CONTRIB_SOURCE_DIR}
    ${OBJDICT_DIR}/${OBJDICT}
    )

################################################################################
# Definitions and flags
################################################################################
ADD_DEFINITIONS(-D_GNU_SOURCE -D_POSIX_C_SOURCE=200112L)
ADD_DEFINITIONS(-DNMT_MAX_NODE_ID=254)
ADD_DEFINITIONS(-DCONFIG_INCLUDE_PDO)
ADD_DEFINITIONS(-DCONFIG_INCLUDE_SDO_ASND)
ADD_DEFINITIONS(-DCONFIG_INCLUDE_CFM)

IF(CFG_KERNEL_STACK_DIRECTLINK)
    ADD_DEFINITIONS(-DCONFIG_KERNELSTACK_DIRECTLINK)
ENDIF()

SET(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -std=c99 -pthread")

################################################################################
# Architecture libraries
################################################################################
OPTION(CFG_USE_PCAP_EDRV "Link libpcap (only if the stack was built with the pcap Edrv)" OFF)

SET(ARCH_LIBRARIES pthread rt)
IF(CFG_USE_PCAP_EDRV)
    FIND_PROGRAM(PCAP_CONFIG NAMES pcap-config)
    IF(PCAP_CONFIG)
        EXECUTE_PROCESS(COMMAND ${PCAP_CONFIG} --libs
                        OUTPUT_VARIABLE PCAP_LDFLAGS OUTPUT_STRIP_TRAILING_WHITESPACE)
        SET(ARCH_LIBRARIES ${ARCH_LIBRARIES} ${PCAP_LDFLAGS})
    ELSE()
        SET(ARCH_LIBRARIES ${ARCH_LIBRARIES} pcap)
    ENDIF()
ENDIF()

################################################################################
# Target
################################################################################
ADD_EXECUTABLE(powerlinkd ${DAEMON_SOURCES})
OPLK_LINK_LIBRARIES(powerlinkd)
TARGET_LINK_LIBRARIES(powerlinkd ${ARCH_LIBRARIES})

# Copy the CDC next to the binary if it has already been generated.
IF(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/mnobd.cdc)
    ADD_CUSTOM_COMMAND(TARGET powerlinkd POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                ${CMAKE_CURRENT_SOURCE_DIR}/config/mnobd.cdc
                $<TARGET_FILE_DIR:powerlinkd>/mnobd.cdc)
ENDIF()

################################################################################
# Installation
################################################################################
INSTALL(TARGETS powerlinkd RUNTIME DESTINATION bin)
IF(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/mnobd.cdc)
    INSTALL(FILES ${CMAKE_CURRENT_SOURCE_DIR}/config/mnobd.cdc DESTINATION etc/powerlink)
ENDIF()
IF(EXISTS ${TOOLS_DIR}/linux/set_prio)
    INSTALL(PROGRAMS ${TOOLS_DIR}/linux/set_prio DESTINATION bin)
ENDIF()
