# The build of every project of this kind: the library, the program and one test executable per tests/<name>.test.cpp (below).
cmake_minimum_required(VERSION 3.20)
project(project LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_definitions(_USE_MATH_DEFINES)   # M_PI and kin on every C library (glibc has them anyway; MinGW and MSVC only with this)
option(SANITIZE "build with AddressSanitizer and UBSan" OFF)
if(SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
enable_testing()

# What the kit's other parts and the project add to the build: every cmake/*.cmake, in name order. Each may append to PROJECT_LIBRARIES (what the library, the
# program and the tests link) and to TEST_LIBRARIES (the tests alone).
set(PROJECT_LIBRARIES "")
set(TEST_LIBRARIES "")
file(GLOB BUILD_PARTS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/cmake/*.cmake)
foreach(part ${BUILD_PARTS})
  include(${part})
endforeach()
add_compile_options(-Wall -Wextra -Werror)   # after them: a package's own sources are not held to it

# The library (project_lib) is every src/*.cpp except main.cpp; the program (app) is main.cpp; each tests/<name>.test.cpp is its own executable test_<name>.
file(GLOB LIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(FILTER LIB_SOURCES EXCLUDE REGEX "/main\\.cpp$")
if(LIB_SOURCES OR CMAKE_AUTOMOC)   # a code generator that reads the headers makes a source of its own
  file(GLOB_RECURSE LIB_HEADERS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/include/*.hpp ${CMAKE_SOURCE_DIR}/include/*.h ${CMAKE_SOURCE_DIR}/src/*.hpp ${CMAKE_SOURCE_DIR}/src/*.h)
  add_library(project_lib STATIC ${LIB_SOURCES} ${LIB_HEADERS})
  target_include_directories(project_lib PUBLIC include src)
  target_link_libraries(project_lib PUBLIC ${PROJECT_LIBRARIES})
else()
  # An app-only project (hello world: src/main.cpp alone) has no library sources; its headers still reach the app and the tests.
  add_library(project_lib INTERFACE)
  target_include_directories(project_lib INTERFACE include src)
  target_link_libraries(project_lib INTERFACE ${PROJECT_LIBRARIES})
endif()
# The app exists only when the project has a src/main.cpp (a library-only project has none).
if(EXISTS ${CMAKE_SOURCE_DIR}/src/main.cpp)
  add_executable(app src/main.cpp)
  target_link_libraries(app project_lib)
endif()

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.test.cpp)
foreach(t ${TEST_SOURCES})
  get_filename_component(n ${t} NAME_WE)
  add_executable(test_${n} ${t} tests/helpers/main.cpp)
  target_include_directories(test_${n} PRIVATE tests)
  target_link_libraries(test_${n} project_lib ${TEST_LIBRARIES})
  if(TARGET app)
    add_dependencies(test_${n} app)
    target_compile_definitions(test_${n} PRIVATE APP_PATH="$<TARGET_FILE:app>")
  endif()
  add_test(NAME ${n} COMMAND test_${n})
endforeach()
