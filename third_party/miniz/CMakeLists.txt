add_library(miniz STATIC miniz.c miniz.h)
target_include_directories(miniz SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(miniz PUBLIC MINIZ_NO_STDIO)
