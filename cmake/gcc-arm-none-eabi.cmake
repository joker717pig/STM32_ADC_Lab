# =============================================================================
#  ARM GNU GCC 交叉工具链文件（STM32 Cortex-M 系列）
#
#  命令行用法：
#    cmake -B build -G Ninja \
#          -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake \
#          -DARM_TOOLCHAIN_DIR="D:/ARM_GCC/13.3 rel1/bin"
#
#  编译器位置优先级：-DARM_TOOLCHAIN_DIR=xxx > 环境变量 ARM_TOOLCHAIN_DIR > PATH
#  （VS Code 中由 .vscode/cmake-kits.json 通过环境变量自动指定，无需手动配置）
# =============================================================================
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(ARM_TOOLCHAIN_DIR "" CACHE PATH "arm-none-eabi 工具链 bin 目录（留空则从 PATH 查找）")

if(NOT ARM_TOOLCHAIN_DIR AND DEFINED ENV{ARM_TOOLCHAIN_DIR})
    set(ARM_TOOLCHAIN_DIR $ENV{ARM_TOOLCHAIN_DIR})
endif()

set(TC_PREFIX arm-none-eabi-)
if(ARM_TOOLCHAIN_DIR)
    set(TC_PREFIX "${ARM_TOOLCHAIN_DIR}/arm-none-eabi-")
endif()

# Windows 上必须带 .exe 后缀，否则 CMake 无法通过编译器全路径存在性检查
set(TC_EXE "")
if(WIN32)
    set(TC_EXE ".exe")
endif()

set(CMAKE_C_COMPILER   "${TC_PREFIX}gcc${TC_EXE}")
set(CMAKE_CXX_COMPILER "${TC_PREFIX}g++${TC_EXE}")
set(CMAKE_ASM_COMPILER "${TC_PREFIX}gcc${TC_EXE}")
set(CMAKE_OBJCOPY      "${TC_PREFIX}objcopy${TC_EXE}" CACHE FILEPATH "objcopy")
set(CMAKE_OBJDUMP      "${TC_PREFIX}objdump${TC_EXE}" CACHE FILEPATH "objdump")
set(CMAKE_SIZE         "${TC_PREFIX}size${TC_EXE}"    CACHE FILEPATH "size")

# 交叉编译：只做静态库链接测试，不在主机上运行测试程序
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
