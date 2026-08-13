#ifndef __APP_UPDATE__
#define __APP_UPDATE__

#include "usart.h"

#include "crc.h"
#include "Int_w25q32.h"
#include "Int_w24c02.h"
#include "Int_llcc68.h"
#define BOOTLOADER_UART_REC_BUFF_LEN 32

#define CAN_UPDATE_CMD_ID 0
// 更新指令
#define APP_UPDATE_CMD "sgg"
#define APP_UPDATE_CMD_LEN 3

// 存储更新状态的位置
#define CHECK_UPDATE_ADDR 0x10
// 更新状态的值
#define BOOT_UPDATE 0X01
#define BOOT_NO_UPDATE 0X02
// 添加校验的秘钥
#define CHECK_KEY_ADDR 0X11
#define CHECK_KEY 0X5A6B

// 16k缓冲区 接收整个程序
#define APP_DATA_MAX_LEN 16384

// w25q32 存放元数据的地址  存放到第0扇
#define FLASH_META_ADDR 0x000000

// w25q32 存放程序的地址  存放到第一扇
#define FLASH_APP_ADDR 0x001000

// 程序状态机
typedef enum
{
    UPDATE_IDLE = 0,
    UPDATE_RECV_SEND_CMD,
    UPDATE_RECV_DATA,
    UPDATE_RECV_CHECK_DATA,
    UPDATE_RECV_BOOT_UPDATE,
    UPDATE_END
} Update_State_t;

/**
 * @brief 接收串口数据  =>  收到更新标记 => 发送CAN的更新指令
 *
 */
void App_update_init(void);

/**
 * @brief 使用CAN发送更新指令
 *
 */
void App_update_send_update_cmd(void);

/**
 * @brief CAN接收程序数据  保存到W25Q32
 *
 */
void App_update_receive_app_data(void);

/**
 * @brief 修改在W24C02中的更新标志位
 *
 */
void App_update_change_boot_mode(void);

/**
 * @brief 循环调用 执行状态机逻辑
 *
 */
void App_update_work(void);

#endif // __APP_UPDATE__
