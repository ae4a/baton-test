cmake_minimum_required(VERSION 3.15)

project(baton)

add_executable(${PROJECT_NAME} src/main.cpp)

# Setup language and env

set_property(TARGET ${PROJECT_NAME} PROPERTY CXX_STANDARD 23)

set(AUDIO_PROVIDER SDL)
add_subdirectory(src/audio)

# Libs

set(FETCHCONTENT_QUIET FALSE)
include(FetchContent)

FetchContent_Declare(fmt
  GIT_REPOSITORY https://github.com/fmtlib/fmt.git
  GIT_VERSION v11.2.0
)

FetchContent_Declare(spdlog
  GIT_REPOSITORY https://github.com/gabime/spdlog
  GET_VERSION v1.15.3
)

# FetchContent_Declare(raylib
#   GIT_REPOSITORY https://github.com/raysan5/raylib
#   GIT_VERSION v5.5
# ) 

FetchContent_Declare(whisper
  GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp
  GIT_VERSION v1.7.6
)

FetchContent_Declare(sdl
  GIT_REPOSITORY https://github.com/libsdl-org/SDL
  GIT_TAG        release-3.2.18
)

FetchContent_MakeAvailable(spdlog sdl fmt whisper)

target_include_directories(${PROJECT_NAME} PUBLIC ./src/)

# Setup libs
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)

# Third party libs
target_link_libraries(${PROJECT_NAME} PUBLIC fmt::fmt whisper SDL2)

# Components
target_link_libraries(${PROJECT_NAME} PRIVATE AudioProvider)

