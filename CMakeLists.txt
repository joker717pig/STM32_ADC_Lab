# =============================================================================
#  STM32_ADC_Lab — CMake 工程（STM32F103RCT6 / ARM GNU GCC / CubeMX HAL）
#
#  源码全部复用 CubeMX 生成的工程树（Core + Drivers），不复制任何驱动文件：
#   - 启动文件 : startup_gcc/startup_stm32f103xe.s（ST 官方 GCC 语法模板；
#     MDK-ARM/startup_stm32f103xe.s 为 ARMCC 语法，GCC 无法编译，仅保留给 CubeMX 用）
#   - 链接脚本 : STM32F103RCTx_FLASH.ld（已按 RCT6 修正为 Flash 256K / RAM 48K）
#   - CMSIS 核心、设备头、HAL 驱动、系统时钟文件全部取自 Drivers/ 与 Core/
#
#  与 Keil MDK 零依赖：本工程用 arm-none-eabi-gcc 独立编译。
# =============================================================================
cmake_minimum_required(VERSION 3.21)

project(STM32_ADC_Lab LANGUAGES C ASM)

# ---- 导出 compile_commands.json（供 VS Code IntelliSense/clangd 使用）----
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---- 目标芯片编译选项（Cortex-M3，无 FPU）----
set(CPU_OPTIONS -mcpu=cortex-m3 -mthumb)

# ---- 源码收集 ----
# GCC 启动汇编
set(STARTUP_ASM ${CMAKE_CURRENT_SOURCE_DIR}/startup_gcc/startup_stm32f103xe.s)

# CubeMX 应用代码（main.c / adc.c / gpio.c / stm32f1xx_it.c / stm32f1xx_hal_msp.c / system_stm32f1xx.c ...）
file(GLOB CORE_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Core/Src/*.c)

# HAL 驱动（自动收录全部模块；模块裁剪由 stm32f1xx_hal_conf.h 决定；排除 *_template.c）
file(GLOB HAL_SRCS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/*.c)
list(FILTER HAL_SRCS EXCLUDE REGEX "_template\\.c$")

add_executable(${PROJECT_NAME} ${STARTUP_ASM} ${CORE_SRCS} ${HAL_SRCS})

# 输出文件统一命名为 STM32_ADC_Lab.elf（烧录/调试配置均按此引用）
set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".elf")

# ---- 头文件路径（与 MDK 工程一致）----
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Core/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Inc
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Inc/Legacy
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Device/ST/STM32F1xx/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/Drivers/CMSIS/Include
)

# ---- 芯片宏定义（与 MDK 工程 uvprojx 中的定义一致）----
target_compile_definitions(${PROJECT_NAME} PRIVATE
    USE_HAL_DRIVER
    STM32F103xE
)

# ---- 编译选项 ----
target_compile_options(${PROJECT_NAME} PRIVATE
    ${CPU_OPTIONS}
    -Wall -Wextra
    -fdata-sections -ffunction-sections
    $<$<CONFIG:Debug>:-Og -g3>
    $<$<CONFIG:Release>:-Os>
    $<$<CONFIG:MinSizeRel>:-Os>
    $<$<CONFIG:RelWithDebInfo>:-O2 -g>
)

# ---- 链接选项 ----
target_link_options(${PROJECT_NAME} PRIVATE
    ${CPU_OPTIONS}
    -T${CMAKE_CURRENT_SOURCE_DIR}/STM32F103RCTx_FLASH.ld
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_BINARY_DIR}/${PROJECT_NAME}.map
    -Wl,--print-memory-usage
    --specs=nano.specs
    --specs=nosys.specs
)

# ---- 构建后处理：生成 HEX / BIN，并打印体积报告 ----
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O ihex   $<TARGET_FILE:${PROJECT_NAME}> ${CMAKE_BINARY_DIR}/${PROJECT_NAME}.hex
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${PROJECT_NAME}> ${CMAKE_BINARY_DIR}/${PROJECT_NAME}.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>
    COMMENT "Generating .hex / .bin and size report"
)
