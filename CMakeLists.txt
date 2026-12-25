cmake_minimum_required(VERSION 3.21)
project(GeoDark VERSION 0.26.1225.0 LANGUAGES CXX RC)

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
set(GEODARK_RESOURCES
    "${CMAKE_CURRENT_BINARY_DIR}/geodark.rc"
    "${CMAKE_CURRENT_BINARY_DIR}/geodark.manifest")

add_library(geodark_solar STATIC src/solar.cpp src/policy.cpp)
target_include_directories(geodark_solar PUBLIC src)

add_library(geodark_common STATIC src/settings.cpp)
target_include_directories(geodark_common PUBLIC src)
target_link_libraries(geodark_common PUBLIC geodark_solar advapi32 user32)
target_compile_definitions(geodark_common PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

add_executable(GeoDark WIN32 src/core.cpp src/location.cpp ${GEODARK_RESOURCES})
target_link_libraries(GeoDark PRIVATE geodark_common windowsapp iphlpapi)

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
