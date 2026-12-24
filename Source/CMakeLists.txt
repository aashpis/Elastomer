cmake_minimum_required(VERSION 3.15)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "")
endif()
project(Elastomer VERSION 1.0.0 LANGUAGES C CXX)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
add_subdirectory(dpf)

set(ELASTOMER_TARGETS vst3 clap jack)
if(APPLE)
  list(APPEND ELASTOMER_TARGETS au)
endif()
dpf_add_plugin(Elastomer
  TARGETS ${ELASTOMER_TARGETS}
  UI_TYPE opengl
  USE_FILE_BROWSER
  FORCE_NATIVE_AUDIO_FALLBACK
  FILES_COMMON src/Wavetables.cpp
  FILES_DSP src/ElastomerPlugin.cpp
  FILES_UI  src/ElastomerUI.cpp)
target_include_directories(Elastomer PUBLIC src)

add_executable(elastomer_render tools/render.cpp src/Wavetables.cpp)
