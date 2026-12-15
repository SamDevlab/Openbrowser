cmake_minimum_required(VERSION 3.20)
project(OpenbrowserRendererFuzz LANGUAGES CXX)

option(OPENBROWSER_RENDERER_FUZZ_STANDALONE "Use deterministic mutation driver instead of libFuzzer" OFF)
get_filename_component(REPOSITORY_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

foreach(target IN ITEMS html css)
    add_executable(fuzz_${target}
        fuzz_${target}.cpp
        "${REPOSITORY_ROOT}/src/experimental_renderer/html_parser.cpp"
        "${REPOSITORY_ROOT}/src/experimental_renderer/css.cpp")
    target_include_directories(fuzz_${target} PRIVATE "${REPOSITORY_ROOT}/src")
    target_compile_features(fuzz_${target} PRIVATE cxx_std_20)
    if(OPENBROWSER_RENDERER_FUZZ_STANDALONE)
        target_sources(fuzz_${target} PRIVATE fuzz_driver.cpp)
        target_compile_options(fuzz_${target} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(fuzz_${target} PRIVATE -fsanitize=address,undefined)
    else()
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            message(FATAL_ERROR "libFuzzer requires Clang; use OPENBROWSER_RENDERER_FUZZ_STANDALONE with GCC")
        endif()
        target_compile_options(fuzz_${target} PRIVATE -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer)
        target_link_options(fuzz_${target} PRIVATE -fsanitize=fuzzer,address,undefined)
    endif()
endforeach()
