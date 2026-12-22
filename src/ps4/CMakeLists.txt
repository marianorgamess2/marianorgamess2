cmake_minimum_required(VERSION 3.16)
project(horizon_launcher LANGUAGES C CXX)

if(NOT DEFINED ORBIS_COMPAT_DIR OR NOT PS4)
  message(FATAL_ERROR "This target must be configured with the Orbis SDK toolchain.")
endif()

add_executable(horizon_launcher main.cpp)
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
