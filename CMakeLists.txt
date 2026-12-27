cmake_minimum_required(VERSION 3.28)
project(KasirStok VERSION 1.0.0 LANGUAGES C CXX)

if(NOT MSVC)
  message(FATAL_ERROR "Kasir Stok dibangun dengan MSVC di Windows. Lihat README.")
endif()

if(NOT CMAKE_PREFIX_PATH)
  if(DEFINED ENV{KASIRSTOK_QT})
    set(CMAKE_PREFIX_PATH "$ENV{KASIRSTOK_QT}")
  else()
    set(CMAKE_PREFIX_PATH "C:/Qt/6.12.1/msvc2022_64")
  endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

find_package(Qt6 6.12 REQUIRED COMPONENTS Core Gui Widgets Network Sql Svg PrintSupport LinguistTools Test)
qt_standard_project_setup()

add_subdirectory(third_party/miniz)

add_compile_options(/W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

enable_testing()
add_subdirectory(src/core)
add_subdirectory(src/app)
add_subdirectory(tests)
