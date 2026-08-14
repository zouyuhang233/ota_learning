#include "App_bootloader.h"

/* ============================== 全局变量 ============================== */

/** "start:len" 启动命令接收缓冲区 */
uint8_t  app_rec_start_buff[64] = {0};
/** "start:len" 命令实际接收长度 */
uint16_t app_rec_start_len = 0;

/** APP 程序总字节数（从 "start:len" 命令解析得到） */
uint32_t app_rec_total_len = 0;

/* 按键结束接收功能已注释（避免 KEY1 误触发） */
// uint8_t flag = 0;

/** 最近一次接收时间戳（ms），在 Int_bootloader.c 的 IDLE 回调中更新 */
extern uint32_t last_rec_time;
/** 累计已接收字节数（在 Int_bootloader.c 中累加） */
extern uint16_t uart_rec_full_len;

/** Bootloader 当前状态（由 App_bootloader_work 调度） */
Bootloader_status boot_status = BOOTLOADER_STATUS_INIT;

/* ========================== 初始化：打印启动日志 ========================== */

/**
 * @brief  Bootloader 初始化：打印启动日志，进入 INIT 状态等待用户命令
 */
void App_bootloader_init(void)
{
    printf("bootloader start\r\n");
    printf("wait user send data\r\n");
    printf("send 'start:len' to start\r\n");
    boot_status = BOOTLOADER_STATUS_INIT;
}

/* ============== 状态 INIT：解析 "start:len" 启动命令 ============== */

/**
 * @brief  阻塞等待并解析 "start:len" 命令
 * @note   阻塞接收最多 64 字节，命令格式："start:<总字节数>\r\n"
 *         解析成功 → 进入 RUN 状态；解析失败 → 打印错误并保持 INIT（可重发，无需重启）
 */
void App_bootloader_run(void)
{
    /* 阻塞接收至缓冲区满或检测到 IDLE 空闲帧（超时 0xffffff ≈ 无限等待） */
    HAL_UARTEx_ReceiveToIdle(&huart1, app_rec_start_buff, 64, &app_rec_start_len, 0xffffff);

    if (app_rec_start_len > 0)
    {
        /* 查找 "start:" 前缀 */
        char *start_str = strstr((char *)app_rec_start_buff, "start:");
        if (start_str != NULL)
        {
            /* atoi 解析冒号后 6 个字符偏移处的数字字符串 */
            app_rec_total_len = atoi(start_str + 6);
            if (app_rec_total_len > 0)
            {
                printf("app len: %d\r\n", app_rec_total_len);
                boot_status = BOOTLOADER_STATUS_RUN;
            }
            else
            {
                printf("len error\r\n");
            }
        }
        else
        {
            printf("data error\r\n");
        }
    }
}

/* ============ 状态 REC_DATA：空闲 2s 后判定接收完成 ============ */

/**
 * @brief  监听接收完成：距上次收到数据 > 2s 即判定传输完成
 * @note   切换到 CHECK_DATA 状态
 * @note   （原硬件按键方式已注释）
 */
void App_bootloader_rec_data(void)
{
    /* 软件方式：从最近一次数据接收开始计时，> 2s 无新数据则视为完成 */
    if (last_rec_time != 0 && (HAL_GetTick() - last_rec_time > 2000))
    {
        boot_status = BOOTLOADER_STATUS_CHECK_DATA;
    }

    /* （2）硬件方式：按键结束（已注释） */
    // if (flag)
    // {
    //     boot_status = BOOTLOADER_STATUS_CHECK_DATA;
    // }
}

/* ============ 状态 CHECK_DATA：校验接收字节数 ============ */

/**
 * @brief  校验累计接收字节数与 start:len 期望值是否一致
 * @retval 0 长度一致，进入 JUMP_APP
 * @retval 1 长度不一致，调用方应触发 NVIC_SystemReset
 */
uint8_t App_bootloader_check_data(void)
{
    if (uart_rec_full_len == app_rec_total_len)
    {
        printf("app rec ok\r\n");
        boot_status = BOOTLOADER_STATUS_JUMP_APP;
        return 0;
    }
    else
    {
        /* 诊断输出：期望 vs 实收，便于定位是否丢字节 */
        printf("app rec error. expected=%d actual=%d\r\n", app_rec_total_len, uart_rec_full_len);
    }
    return 1;
}

/* ================== 状态 JUMP_APP：执行跳转 ================== */

/**
 * @brief  执行跳转（封装 Int_bootloader_jump_to_app）
 * @retval 0 跳转成功（不应返回）
 * @retval 1 校验失败，调用方应触发 NVIC_SystemReset
 */
uint8_t App_bootloader_jump_app(void)
{
    printf("jump to app\r\n");
    return Int_bootloader_jump_to_app();
}

/* ======================== 主调度器（状态机） ======================== */

/**
 * @brief  Bootloader 主调度器：基于 boot_status 切换处理函数
 * @note   在 main 的 while(1) 中循环调用
 * @note   状态流转：
 *           INIT       → 等待 start:len
 *           RUN        → 擦 FLASH 准备 + 启动接收 → REC_DATA
 *           REC_DATA   → 空闲 2s 判定完成 → CHECK_DATA
 *           CHECK_DATA → 一致则跳转；不一致则 NVIC_SystemReset
 *           JUMP_APP   → 成功跳转（不返回）；失败则 NVIC_SystemReset
 */
void App_bootloader_work(void)
{
    switch (boot_status)
    {
    case BOOTLOADER_STATUS_INIT:
        App_bootloader_run();
        break;

    case BOOTLOADER_STATUS_RUN:
        /* 提前擦除 10 页（20KB）作为初始可写区域 */
        Int_bootloader_erase_flash(APP_START_ADDR, 10);
        printf("flash erase ok\n");
        printf("ready to receive app\n");
        // flag = 0;   /* 按键功能已注释 */
        boot_status = BOOTLOADER_STATUS_REC_DATA;
        Int_bootloader_receive_app();
        break;

    case BOOTLOADER_STATUS_REC_DATA:
        App_bootloader_rec_data();
        break;

    case BOOTLOADER_STATUS_CHECK_DATA:
        if (App_bootloader_check_data())
        {
            printf("app rec error, system reset\n");
            NVIC_SystemReset();
        }
        break;

    case BOOTLOADER_STATUS_JUMP_APP:
        if (App_bootloader_jump_app())
        {
            printf("jump app error, system reset\n");
            NVIC_SystemReset();
        }
        break;

    default:
        break;
    }
}