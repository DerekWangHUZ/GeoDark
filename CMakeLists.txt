cmake_minimum_required(VERSION 3.21)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" GEODARK_VERSION LIMIT_COUNT 1)
string(STRIP "${GEODARK_VERSION}" GEODARK_VERSION)
project(GeoDark VERSION ${GEODARK_VERSION} LANGUAGES CXX RC)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "GeoDark requires 64-bit Windows")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
  add_compile_options(/W4 /utf-8)
endif()

# Four-part version metadata for Win32 version resources and side-by-side manifest.
set(GEODARK_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(GEODARK_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(GEODARK_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(GEODARK_VERSION_TWEAK "${PROJECT_VERSION_TWEAK}")
foreach(version_part GEODARK_VERSION_MINOR GEODARK_VERSION_PATCH GEODARK_VERSION_TWEAK)
  if("${${version_part}}" STREQUAL "")
    set(${version_part} 0)
  endif()
endforeach()
set(GEODARK_VERSION_DOTTED
    "${GEODARK_VERSION_MAJOR}.${GEODARK_VERSION_MINOR}.${GEODARK_VERSION_PATCH}.${GEODARK_VERSION_TWEAK}")
set(GEODARK_VERSION_COMMA
    "${GEODARK_VERSION_MAJOR},${GEODARK_VERSION_MINOR},${GEODARK_VERSION_PATCH},${GEODARK_VERSION_TWEAK}")

configure_file(resources/geodark.rc.in "${CMAKE_CURRENT_BINARY_DIR}/geodark.rc" @ONLY)
configure_file(resources/geodark.manifest.in "${CMAKE_CURRENT_BINARY_DIR}/geodark.manifest" @ONLY)
configure_file(resources/geodark.apply.rc.in "${CMAKE_CURRENT_BINARY_DIR}/geodark.apply.rc" @ONLY)
configure_file(resources/geodark.apply.manifest.in "${CMAKE_CURRENT_BINARY_DIR}/geodark.apply.manifest" @ONLY)
set(GEODARK_RESOURCES
    "${CMAKE_CURRENT_BINARY_DIR}/geodark.rc"
    "${CMAKE_CURRENT_BINARY_DIR}/geodark.manifest")
set(GEODARK_APPLY_RESOURCES
    "${CMAKE_CURRENT_BINARY_DIR}/geodark.apply.rc"
    "${CMAKE_CURRENT_BINARY_DIR}/geodark.apply.manifest")

add_library(geodark_solar STATIC src/solar.cpp src/policy.cpp)
target_include_directories(geodark_solar PUBLIC src)

add_library(geodark_common STATIC src/settings.cpp src/appearance.cpp src/apply_protocol.cpp)
target_include_directories(geodark_common PUBLIC src)
target_link_libraries(geodark_common PUBLIC geodark_solar advapi32 user32)
target_compile_definitions(geodark_common PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(GeoDark WIN32 src/core.cpp src/location.cpp ${GEODARK_RESOURCES})
target_link_libraries(GeoDark PRIVATE geodark_common windowsapp iphlpapi)

add_library(geodark_imaging STATIC src/image_store.cpp)
target_link_libraries(geodark_imaging PUBLIC geodark_common windowscodecs bcrypt shell32 ole32)

add_executable(GeoDark.Apply WIN32 src/apply_worker.cpp ${GEODARK_APPLY_RESOURCES})
target_link_libraries(GeoDark.Apply PRIVATE geodark_imaging windowsapp)

if(MSVC)
  target_compile_options(GeoDark PRIVATE /Gy $<$<CONFIG:Release>:/O1>)
  target_link_options(GeoDark PRIVATE $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
endif()

enable_testing()
add_executable(geodark_solar_tests tests/solar_tests.cpp)
target_link_libraries(geodark_solar_tests PRIVATE geodark_solar)
add_test(NAME solar COMMAND geodark_solar_tests)

add_executable(geodark_validation_tests tests/validation_tests.cpp)
target_link_libraries(geodark_validation_tests PRIVATE geodark_common)
add_test(NAME validation COMMAND geodark_validation_tests)

add_executable(geodark_appearance_tests tests/appearance_tests.cpp)
target_link_libraries(geodark_appearance_tests PRIVATE geodark_common)
add_test(NAME appearance COMMAND geodark_appearance_tests)

add_executable(geodark_worker_tests tests/worker_tests.cpp)
target_link_libraries(geodark_worker_tests PRIVATE geodark_common)
add_dependencies(geodark_worker_tests GeoDark.Apply)
add_test(NAME worker COMMAND geodark_worker_tests)

add_executable(geodark_imaging_tests tests/imaging_tests.cpp)
target_link_libraries(geodark_imaging_tests PRIVATE geodark_imaging)
add_test(NAME imaging COMMAND geodark_imaging_tests)
