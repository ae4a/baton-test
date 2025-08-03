
# Platform dependent implementation
if (${AUDIO_PROVIDER} STREQUAL SDL)
  add_library(AudioProvider platform/sdl.cpp)
else()
  message(FATAL_ERROR "Invalid audio provider implementation: ${AUDIO_PROVIDER}")
endif()

target_include_directories(AudioProvider PRIVATE ./)

