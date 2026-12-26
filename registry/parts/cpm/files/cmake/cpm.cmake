# Packages of the project, through CPM (https://github.com/cpm-cmake/CPM.cmake): cmake/packages.cmake, when the project has one, names them with CPMAddPackage.
# Their sources are shared by every build of this host (CPM_SOURCE_CACHE, by default ~/.cache/CPM). With SUB0SQUAD_OFFLINE set nothing is downloaded: a package
# that is not in that cache fails the build, by name; a person fetches it by configuring the project once without it.
if(NOT EXISTS ${CMAKE_SOURCE_DIR}/cmake/packages.cmake)
  return()
endif()

if("$ENV{CPM_SOURCE_CACHE}" STREQUAL "")
  set(CPM_SOURCE_CACHE "$ENV{HOME}/.cache/CPM")
else()
  set(CPM_SOURCE_CACHE "$ENV{CPM_SOURCE_CACHE}")
endif()
set(CPM_VERSION 0.43.2)
set(CPM_FILE ${CPM_SOURCE_CACHE}/cpm/CPM_${CPM_VERSION}.cmake)
if(NOT "$ENV{SUB0SQUAD_OFFLINE}" STREQUAL "")
  set(FETCHCONTENT_FULLY_DISCONNECTED ON)
  set(CMAKE_POLICY_DEFAULT_CMP0170 NEW)   # a source that is not there is an error, not a warning
  if(NOT EXISTS ${CPM_FILE})
    message(FATAL_ERROR "cmake/packages.cmake names packages, and this host's package cache holds no CPM ${CPM_VERSION} (${CPM_FILE}): do without packages")
  endif()
elseif(NOT EXISTS ${CPM_FILE})
  file(DOWNLOAD https://github.com/cpm-cmake/CPM.cmake/releases/download/v${CPM_VERSION}/CPM.cmake ${CPM_FILE}
       EXPECTED_HASH SHA256=49a3bef91ceb65bb66d57255e12d1ffd22abc2f6408fa9fe4534c544a2f232aa)
endif()
set(CPM_USE_LOCAL_PACKAGES OFF)
include(${CPM_FILE})
