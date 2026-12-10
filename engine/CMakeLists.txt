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

add_executable(aot
  src/main.cpp
  src/archive.cpp
  src/unpack.cpp
  src/gamedata.cpp
  src/sprite.cpp
  src/room.cpp
  src/model3d.cpp
  src/render.cpp
)

if(TARGET SDL2::SDL2main)
  target_link_libraries(aot PRIVATE SDL2::SDL2main)
endif()
target_link_libraries(aot PRIVATE SDL2::SDL2)

if(MSVC)
  target_compile_options(aot PRIVATE /W4)
else()
  target_compile_options(aot PRIVATE -Wall -Wextra)
endif()

if(MINGW)
  # no runtime DLLs besides SDL2.dll
  target_link_options(aot PRIVATE -static-libgcc -static-libstdc++ -static)
endif()

if(WIN32)
  add_custom_command(TARGET aot POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:aot>)
endif()
