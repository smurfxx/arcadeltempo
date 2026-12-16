cmake_minimum_required(VERSION 3.16)
project(arkoftime LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# SDL2: system package on Linux (libsdl2-dev), or pass
# -DCMAKE_PREFIX_PATH=<SDL2-devel>/x86_64-w64-mingw32 on Windows.
find_package(SDL2 REQUIRED CONFIG)
if(NOT TARGET SDL2::SDL2)
  # older sdl2-config.cmake (e.g. Debian/Ubuntu before SDL 2.0.20) only sets variables
  add_library(SDL2::SDL2 INTERFACE IMPORTED)
  string(STRIP "${SDL2_LIBRARIES}" _sdl2_libs)
  set_target_properties(SDL2::SDL2 PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIRS}"
    INTERFACE_LINK_LIBRARIES "${_sdl2_libs}")
endif()

add_executable(aot
  src/main.cpp
  src/archive.cpp
  src/unpack.cpp
  src/gamedata.cpp
  src/sprite.cpp
  src/room.cpp
  src/model3d.cpp
  src/render.cpp
  src/vm/le.cpp
  src/vm/cpu.cpp
  src/vm/dos.cpp
  src/vm/miles.cpp
)

# test bench for the x86 interpreter
add_executable(aotvm tools/aotvm.cpp src/archive.cpp src/unpack.cpp src/vm/le.cpp src/vm/cpu.cpp src/vm/dos.cpp src/vm/miles.cpp)
target_link_libraries(aotvm PRIVATE SDL2::SDL2)

# the original game on the interpreter
add_executable(aotplay src/play.cpp src/prepare.cpp src/ui/font.cpp src/ui/menu.cpp src/vm/le.cpp src/vm/cpu.cpp src/vm/dos.cpp src/vm/miles.cpp)
target_include_directories(aotplay PRIVATE src)
if(TARGET SDL2::SDL2main)
  target_link_libraries(aotplay PRIVATE SDL2::SDL2main)
endif()
target_link_libraries(aotplay PRIVATE SDL2::SDL2)

if(TARGET SDL2::SDL2main)
  target_link_libraries(aot PRIVATE SDL2::SDL2main)
endif()
target_link_libraries(aot PRIVATE SDL2::SDL2)

foreach(t aot aotvm aotplay)
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra)
  endif()
  if(MINGW)
    # no runtime DLLs besides SDL2.dll
    target_link_options(${t} PRIVATE -static-libgcc -static-libstdc++ -static)
  endif()
endforeach()

# Windows: a graphical program, without a console window next to it (its messages go to
# aotplay.log in the save folder)
if(WIN32)
  set_target_properties(aotplay PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# portable Linux build (Steam Deck package): libstdc++ and libgcc inside the binary, so it does not
# depend on the compiler of the machine it was built on; only glibc and SDL2 come from the system
option(AOT_PORTABLE "Link libstdc++/libgcc statically (Linux packages)" OFF)
if(AOT_PORTABLE AND NOT WIN32)
  foreach(t aot aotvm aotplay)
    target_link_options(${t} PRIVATE -static-libgcc -static-libstdc++)
    set_target_properties(${t} PROPERTIES BUILD_RPATH "$ORIGIN/lib" INSTALL_RPATH "$ORIGIN/lib")
  endforeach()
endif()

if(WIN32)
  add_custom_command(TARGET aot POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:aot>)
endif()
