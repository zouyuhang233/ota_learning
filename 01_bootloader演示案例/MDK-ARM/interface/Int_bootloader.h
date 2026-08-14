#ifndef __INT_BOOTLOADER_H
#define __INT_BOOTLOADER_H

#include "usart.h"
#include "stdlib.h"
#include "string.h"

/* ===================== 地址映射（与 .sct 链接脚本保持一致） ===================== */
/* STM32F103ZET6 Flash 总 512KB (0x80000)，
 *  - 0x08000000 ~ 0x08003FFF  : Bootloader 区（16KB）
 *  - 0x08004000 ~ 0x0807FFFF  : APP 区（496KB）
 */
#define BOOTLOADER_UART_REC_BUFF_LEN 512 /**< 单帧最大接收字节数 */

/** APP 区起始地址（FLASH 偏移 0x4000 = Bootloader 之后） */
#define APP_START_ADDR 0x08004000

/** APP 区结束地址（不含） */
#define APP_END_ADDR   0x08080000

/** RAM 起始地址，用于校验栈顶指针是否合法 */
#define STACK_ADDR     0x20000000

/* ============================== 对外 API 接口声明 ============================== */

/**
 * @brief  开启串口接收，进入接收 APP 二进制阶段
 * @note   启动 USART1 的 IDLE 中断+DMA 接收，由 HAL_UARTEx_RxEventCallback 回调处理数据
 */
void Int_bootloader_receive_app(void);

/**
 * @brief  校验 APP 区向量表后跳转执行
 * @retval 0 跳转成功（理论上不应返回）
 * @retval 1 校验失败（栈顶/复位向量非法）
 */
uint8_t Int_bootloader_jump_to_app(void);

/**
 * @brief  提前擦除指定 Flash 区域（按页擦除）
 * @param  page_addr  起始地址，必须按 1KB 页对齐
 * @param  pages      擦除页数
 * @note   内部已包含 FLASH_Unlock/Lock 调用
 */
void Int_bootloader_erase_flash(uint32_t page_addr, uint16_t pages);

#endif /* __INT_BOOTLOADER_H */