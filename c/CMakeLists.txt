cmake_minimum_required(VERSION 3.16)
project(flowmatic C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

option(FLOWMATIC_WITH_THREADS "Build optional thread-based parallel batches" ON)
option(FLOWMATIC_BUILD_EXAMPLES "Build C examples" ON)
option(FLOWMATIC_BUILD_TESTS "Build C tests" ON)
option(FLOWMATIC_C99 "Compile the unthreaded library as C99" OFF)
set(FLOWMATIC_SANITIZE "" CACHE STRING "Sanitizer list, e.g. address,undefined or thread")

if(FLOWMATIC_C99)
  set(CMAKE_C_STANDARD 99)
  set(FLOWMATIC_WITH_THREADS OFF)
endif()

if(MSVC)
  add_compile_options(/W4 /WX)
else()
  add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

if(FLOWMATIC_SANITIZE)
  add_compile_options(-fno-omit-frame-pointer -fsanitize=${FLOWMATIC_SANITIZE})
  add_link_options(-fsanitize=${FLOWMATIC_SANITIZE})
endif()

set(FLOWMATIC_SOURCES
  src/runtime.c
  src/value.c
  src/store.c
  src/json.c
  src/node.c
  src/flow.c
  src/compiler.c
  src/threads.c
)

add_library(flowmatic_objects OBJECT ${FLOWMATIC_SOURCES})
target_include_directories(flowmatic_objects PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
set_target_properties(flowmatic_objects PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(FLOWMATIC_WITH_THREADS)
  target_compile_definitions(flowmatic_objects PUBLIC FLOWMATIC_WITH_THREADS=1)
  if(NOT WIN32)
    find_package(Threads REQUIRED)
  endif()
endif()

add_library(flowmatic_static STATIC $<TARGET_OBJECTS:flowmatic_objects>)
add_library(flowmatic SHARED $<TARGET_OBJECTS:flowmatic_objects>)
set_target_properties(flowmatic_static PROPERTIES OUTPUT_NAME flowmatic)
set_target_properties(flowmatic PROPERTIES OUTPUT_NAME flowmatic)
target_include_directories(flowmatic_static PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_include_directories(flowmatic PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_definitions(flowmatic PRIVATE FLOWMATIC_BUILD FLOWMATIC_SHARED)
target_compile_definitions(flowmatic_static PUBLIC FLOWMATIC_STATIC)

if(FLOWMATIC_WITH_THREADS AND NOT WIN32)
  target_link_libraries(flowmatic PUBLIC Threads::Threads)
  target_link_libraries(flowmatic_static PUBLIC Threads::Threads)
endif()

if(UNIX)
  target_link_libraries(flowmatic PUBLIC m)
  target_link_libraries(flowmatic_static PUBLIC m)
endif()

if(FLOWMATIC_BUILD_EXAMPLES)
  add_executable(flowmatic_hello examples/hello.c)
  add_executable(flowmatic_branching examples/branching.c)
  add_executable(flowmatic_json_workflow examples/json_workflow.c)
  target_link_libraries(flowmatic_hello PRIVATE flowmatic_static)
  target_link_libraries(flowmatic_branching PRIVATE flowmatic_static)
  target_link_libraries(flowmatic_json_workflow PRIVATE flowmatic_static)
endif()

if(FLOWMATIC_BUILD_TESTS)
  enable_testing()
  add_executable(flowmatic_tests tests/test_flowmatic.c)
  target_link_libraries(flowmatic_tests PRIVATE flowmatic_static)
  target_compile_definitions(flowmatic_tests PRIVATE FLOWMATIC_C_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  if(FLOWMATIC_WITH_THREADS AND NOT WIN32)
    target_link_libraries(flowmatic_tests PRIVATE Threads::Threads)
  endif()
  add_test(NAME flowmatic_tests COMMAND flowmatic_tests)
endif()
