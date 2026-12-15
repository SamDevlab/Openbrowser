include(FetchContent)

# Optional, immutable source archive. The production browser never links it.
set(QJS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(QJS_BUILD_LIBC OFF CACHE BOOL "" FORCE)
FetchContent_Declare(quickjs
    URL https://codeload.github.com/quickjs-ng/quickjs/tar.gz/d7215b0ad3fc2c562e8317fd9bca058fd4863804
    URL_HASH SHA256=a49defe70cbcae9226d9fac025af116e87ebae2440dcff1ca3c80b79e1cdef0b
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_GetProperties(quickjs)
if(NOT quickjs_POPULATED)
    FetchContent_Populate(quickjs)
endif()
add_subdirectory("${quickjs_SOURCE_DIR}" "${quickjs_BINARY_DIR}" EXCLUDE_FROM_ALL)

add_library(openbrowser_experimental_runtime src/experimental_runtime/runtime.cpp)
target_compile_features(openbrowser_experimental_runtime PUBLIC cxx_std_20)
target_include_directories(openbrowser_experimental_runtime PUBLIC "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(openbrowser_experimental_runtime PUBLIC Openbrowser::ExperimentalRenderer PRIVATE qjs)
add_executable(openbrowser_interactive_demo src/experimental_runtime/main.cpp)
target_link_libraries(openbrowser_interactive_demo PRIVATE openbrowser_experimental_runtime)

if(OPENBROWSER_BUILD_TESTS)
    add_executable(openbrowser_experimental_runtime_tests tests/experimental_runtime_tests.cpp)
    target_link_libraries(openbrowser_experimental_runtime_tests PRIVATE openbrowser_experimental_runtime)
    add_test(NAME openbrowser.experimental_runtime COMMAND openbrowser_experimental_runtime_tests)
endif()
