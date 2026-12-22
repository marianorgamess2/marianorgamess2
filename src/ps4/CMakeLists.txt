cmake_minimum_required(VERSION 3.16)
project(horizon_launcher LANGUAGES C CXX)

if(NOT DEFINED ORBIS_COMPAT_DIR OR NOT PS4)
  message(FATAL_ERROR "This target must be configured with the Orbis SDK toolchain.")
endif()

option(HORIZON_UI_ONLY "Build the standalone UI preview without Java/JNI" OFF)

if(HORIZON_UI_ONLY)
  add_executable(horizon_launcher main.cpp)
  target_compile_definitions(horizon_launcher PRIVATE HORIZON_UI_ONLY=1)
else()
  set(JAVA25_INCLUDE_DIR "" CACHE PATH "Host JDK 25 JNI headers")
  set(JAVA25_PLATFORM_INCLUDE_DIR "" CACHE PATH "Host JDK 25 platform JNI headers")
  if(NOT EXISTS "${JAVA25_INCLUDE_DIR}/jni.h" OR NOT EXISTS "${JAVA25_PLATFORM_INCLUDE_DIR}/jni_md.h")
    message(FATAL_ERROR "JDK 25 JNI headers are required: pass JAVA25_INCLUDE_DIR and JAVA25_PLATFORM_INCLUDE_DIR")
  endif()
  add_executable(horizon_launcher main.cpp jvm_runner.cpp)
  target_include_directories(horizon_launcher PRIVATE
    "${JAVA25_INCLUDE_DIR}"
    "${JAVA25_PLATFORM_INCLUDE_DIR}"
  )
endif()

target_compile_features(horizon_launcher PRIVATE cxx_std_17)
target_compile_options(horizon_launcher PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(horizon_launcher PRIVATE
  c
  kernel
  c++
  SceUserService
  SceVideoOut
  SceAudioOut
  ScePad
  SceSysmodule
  SDL2
)

if(COMMAND orbis_compat_verify)
  orbis_compat_verify()
endif()

if(COMMAND ps4_create_eboot)
  ps4_create_eboot(horizon_launcher)
endif()
