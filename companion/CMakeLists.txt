cmake_minimum_required(VERSION 3.16)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)  # vita.cmake asks for an old version

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
endif()

project(ReturnToLauncherApp C)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "Return to Launcher")
set(VITA_TITLEID  "RTLCONFIG")

# one version for the app and the plugin, from the VERSION file at the top
file(STRINGS ${CMAKE_SOURCE_DIR}/../VERSION APP_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/../VERSION)

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -O2 -std=gnu11")

add_executable(${PROJECT_NAME} src/main.c src/lang.c src/taicfg.c src/settings.c src/themes.c src/preview.c src/applist.c src/version.c)
target_compile_definitions(${PROJECT_NAME} PRIVATE APP_VERSION="${APP_VERSION}")
target_link_libraries(${PROJECT_NAME}
  vita2d
  SceDisplay_stub SceGxm_stub SceSysmodule_stub SceCtrl_stub SceCommonDialog_stub
  SceAppUtil_stub SceAppMgr_stub ScePgf_stub ScePvf_stub ScePower_stub SceLibKernel_stub
  freetype png jpeg z bz2 m c
)

vita_create_self(eboot.bin ${PROJECT_NAME} UNSAFE)
# The VPK is packed by build.sh: vita-pack-vpk fails on paths with spaces.
