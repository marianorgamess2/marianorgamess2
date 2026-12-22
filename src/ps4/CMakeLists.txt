cmake_minimum_required(VERSION 3.16)
project(horizon_boot_test C)

if(NOT DEFINED ORBIS_COMPAT_DIR OR NOT PS4)
  message(FATAL_ERROR "This target must be configured with the Orbis SDK toolchain.")
endif()

add_executable(horizon_boot main.c)

if(COMMAND orbis_compat_verify)
  orbis_compat_verify()
endif()

if(COMMAND ps4_create_eboot)
  ps4_create_eboot(horizon_boot)
endif()
