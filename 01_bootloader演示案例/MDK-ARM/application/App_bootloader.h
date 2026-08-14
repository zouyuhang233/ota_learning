#ifndef __APP_BOOTLOADER_H
#define __APP_BOOTLOADER_H

#include "Int_bootloader.h"

/**
 * @brief Bootloader 状态机
 * @note  由 App_bootloader_work() 在 main 循环中轮询调度
 */
typedef enum {
    BOOTLOADER_STATUS_INIT,        /**< 初始状态：等待用户发 "start:len" 启动命令 */
    BOOTLOADER_STATUS_RUN,         /**< 准备阶段：擦除 APP 区 FLASH，启用串口接收 */
    BOOTLOADER_STATUS_REC_DATA,    /**< 接收阶段：等待上位机发送 APP 二进制数据 */
    BOOTLOADER_STATUS_CHECK_DATA,  /**< 校验阶段：核对实际接收字节数与 start:len 一致性 */
    BOOTLOADER_STATUS_JUMP_APP     /**< 跳转阶段：校验向量表后跳转到 APP 复位中断 */
} Bootloader_status;

/**
 * @brief  Bootloader 初始化：打印启动日志并进入 INIT 状态
 * @note   在进入 main 循环前调用一次
 */
void App_bootloader_init(void);

/**
 * @brief  处理 INIT 状态：阻塞接收 "start:len" 启动命令
 * @note   仅解析含 "start:" 前缀的字符串，解析成功则进入 RUN 状态
 */
void App_bootloader_run(void);

/**
 * @brief  处理 REC_DATA 状态：检测 2s 无数据后判定接收完成
 * @note   使用软件定时（HAL_GetTick）方式；硬件按键方式已注释
 */
void App_bootloader_rec_data(void);

/**
 * @brief  处理 CHECK_DATA 状态：比对期望/实际长度
 * @retval 0 长度一致，进入 JUMP_APP 状态
 * @retval 1 长度不一致，调用方应 NVC_SystemReset
 */
uint8_t App_bootloader_check_data(void);

/**
 * @brief  处理 JUMP_APP 状态：执行跳转
 * @retval 0 跳转成功（不应返回）
 * @retval 1 校验失败，调用方应 NVIC_SystemReset
 */
uint8_t App_bootloader_jump_app(void);

/**
 * @brief  Bootloader 主调度器：在 main 的 while(1) 中调用
 * @note   根据 boot_status 切换到对应状态处理函数
 */
void App_bootloader_work(void);

#endif /* __APP_BOOTLOADER_H */