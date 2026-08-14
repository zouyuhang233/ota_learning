#include "Int_bootloader.h"

/**
 * @note   设计取舍：串口协议稳定性差（长文件容易丢字节），可选优化方向：
 *         (1) 加钱加内存
 *         (2) 换高速稳定协议（如 CAN）
 *         (3) 降低波特率（当前 115200）
 *         当前选择：先用 115200 跑通流程，再迭代稳定性。
 */

/* ============================== 全局变量 ============================== */

/** 单帧接收缓冲区（由 HAL UART DMA 写入） */
uint8_t  uart_rec_buff[BOOTLOADER_UART_REC_BUFF_LEN] = {0};
/** 当前单帧接收长度（每次 IDLE 中断回调更新） */
uint16_t uart_rec_len = 0;
/** 累计已接收字节总数（用于最终与 app_rec_total_len 比对） */
uint16_t uart_rec_full_len = 0;

/** 已写入 FLASH 的累计偏移量（相对 APP_START_ADDR） */
uint32_t flash_write_offset = 0;
/** 最近一次接收到数据的时间戳（ms），用于检测空闲判定接收完成 */
uint32_t last_rec_time = 0;
/** 上一帧写入后是否遗留 1 字节未配对（半字写入用） */
uint8_t  last_byte_flag = 0;
/** 上一帧遗留的 1 字节（与下一帧首字节配对组成 16bit 半字） */
uint8_t  last_byte = 0;

/* ========================== 内部：FLASH 页擦除 ========================== */

/**
 * @brief  按需擦除当前写入位置所在的页
 * @note   写入区域全为 0xFF 时跳过擦除（已擦过），否则擦 1 页（F103 页大小 1KB）
 */
static void Int_flash_erase(void)
{
    uint8_t  is_erase  = 0;
    uint32_t page_addr = 0;

    /* 遍历当前帧要写入的区域：发现任一字节 != 0xFF 即触发擦除 */
    for (uint16_t i = 0; i < uart_rec_len; i++)
    {
        uint8_t data = *(volatile uint8_t *)(APP_START_ADDR + i + flash_write_offset);
        if (data != 0xFF)
        {
            is_erase = 1;
            /* 对齐到页起始地址（FLASH_PAGE_SIZE = 1024） */
            uint32_t addr = APP_START_ADDR + i + flash_write_offset;
            page_addr = addr - (addr % FLASH_PAGE_SIZE);
            break;
        }
    }

    if (!is_erase) return;

    FLASH_EraseInitTypeDef erase_init;
    erase_init.TypeErase    = FLASH_TYPEERASE_PAGES;
    erase_init.Banks        = FLASH_BANK_1;
    erase_init.PageAddress  = page_addr;
    erase_init.NbPages      = 1;
    uint32_t page_error = 0;
    /* 一次页擦除约 20~30ms */
    HAL_FLASHEx_Erase(&erase_init, &page_error);
}

/* ============== 内部：FLASH 半字写入（处理跨帧奇数字节） ============== */

/**
 * @brief  半字写入（带上一帧遗留字节）
 * @note   本帧首字节与 last_byte 拼成 16bit 半字写入，后续按本帧 (i-1, i) 配对
 */
static void Int_flash_write_with_last(void)
{
    for (uint16_t i = 0; i < uart_rec_len; i += 2)
    {
        uint32_t flash_addr = APP_START_ADDR + i + flash_write_offset;
        uint16_t data16;
        if (i == 0)
        {
            /* 低字节=上次遗留，高字节=本帧第 0 字节 */
            data16 = last_byte | (uart_rec_buff[i] << 8);
        }
        else
        {
            data16 = uart_rec_buff[i - 1] | (uart_rec_buff[i] << 8);
        }
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, flash_addr, data16);
    }
}

/**
 * @brief  半字写入（无遗留字节，纯本帧配对）
 * @note   仅对 (i, i+1) 配对的对执行写入，最后不足 2 字节的尾字节由调用方另存
 */
static void Int_flash_write_no_last(void)
{
    for (uint16_t i = 0; i < uart_rec_len; i += 2)
    {
        if (i + 1 < uart_rec_len)
        {
            uint32_t flash_addr = APP_START_ADDR + i + flash_write_offset;
            uint16_t data16 = uart_rec_buff[i] | (uart_rec_buff[i + 1] << 8);
            HAL_FLASH_Program(FLASH_TYPEPROGRAM_HALFWORD, flash_addr, data16);
        }
    }
}

/**
 * @brief  半字写入主调度：处理跨帧奇数字节配对并更新偏移量
 * @note   状态机（按 (本次长度 + 是否遗留) 的奇偶性分类）：
 *           无遗留 + 偶  → 无遗留写入；偏移 += len
 *           无遗留 + 奇  → 无遗留写入；保留尾字节；偏移 += len-1；置位遗留标志
 *           有遗留 + 偶  → 带遗留写入；偏移 += len+1
 *           有遗留 + 奇  → 带遗留写入；保留尾字节；偏移 += len
 */
static void Int_flash_write_halfword(void)
{
    if ((uart_rec_len + last_byte_flag) % 2 == 0)
    {
        /* 本次之后无剩余字节 */
        if (last_byte_flag)
        {
            Int_flash_write_with_last();
            flash_write_offset += uart_rec_len + 1;
        }
        else
        {
            Int_flash_write_no_last();
            flash_write_offset += uart_rec_len;
        }
        last_byte_flag = 0;
    }
    else
    {
        /* 本次之后剩余 1 字节，留到下一帧配对 */
        if (last_byte_flag)
        {
            Int_flash_write_with_last();
            last_byte = uart_rec_buff[uart_rec_len - 1];
            flash_write_offset += uart_rec_len;
        }
        else
        {
            Int_flash_write_no_last();
            last_byte = uart_rec_buff[uart_rec_len - 1];
            flash_write_offset += uart_rec_len - 1;
        }
        last_byte_flag = 1;
    }
}

/* ============================ UART 接收事件回调 ============================ */

/**
 * @brief  串口 IDLE 中断回调：写入 FLASH + 重启下一次接收
 * @param  huart 触发回调的 UART 句柄
 * @param  Size  本次 IDLE 帧实际接收字节数
 * @note   处理流程：记录时间戳 → 解锁 FLASH → 按需擦页 → 半字写入 → 加锁 → 清空缓冲 → 重启 DMA
 * @warning HAL 中断回调中调用 printf 会显著占用资源，谨慎使用
 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t Size)
{
    if (huart->Instance == USART1)
    {
        /* 记录本次接收时间戳（用于上层检测空闲 2s） */
        last_rec_time = HAL_GetTick();

        /* 累计已接收字节数 */
        uart_rec_len = Size;
        uart_rec_full_len += uart_rec_len;

        /* 解锁 FLASH → 写入 → 加锁（写入期间不可重入） */
        HAL_FLASH_Unlock();
        Int_flash_erase();            /* 按需擦除 1 页 */
        Int_flash_write_halfword();   /* 半字写入（处理跨帧奇数） */
        HAL_FLASH_Lock();

        /* 清空缓冲 + 清 IDLE/OVERRUN 残留标志 + 重启下一帧接收 */
        memset(uart_rec_buff, 0, BOOTLOADER_UART_REC_BUFF_LEN);
        __HAL_UART_CLEAR_OREFLAG(&huart1);
        __HAL_UART_CLEAR_IDLEFLAG(&huart1);
        HAL_UARTEx_ReceiveToIdle_IT(&huart1, uart_rec_buff, BOOTLOADER_UART_REC_BUFF_LEN);
    }
}

/* ============================== 接收启动接口 ============================== */

/**
 * @brief  启动串口接收 APP 数据
 * @note   清残留标志后开启 IDLE 中断接收，每次 IDLE 触发 HAL_UARTEx_RxEventCallback
 */
void Int_bootloader_receive_app(void)
{
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    __HAL_UART_CLEAR_IDLEFLAG(&huart1);
    HAL_UARTEx_ReceiveToIdle_IT(&huart1, uart_rec_buff, BOOTLOADER_UART_REC_BUFF_LEN);
}

/* ============================== 跳转至 APP ============================== */

/**
 * @brief  校验 APP 区向量表并跳转执行
 * @note   流程：栈顶指针合法性 → 复位向量合法性 → 关闭全局中断 → HAL 反初始化 →
 *         设置 MSP → 重定向 VTOR → 函数指针跳转
 * @retval 0 跳转成功（不应返回）
 * @retval 1 校验失败
 */
uint8_t Int_bootloader_jump_to_app(void)
{
    typedef void (*pFunc)(void);

    /* 1. 读取并校验 APP 区向量表 */
    uint32_t app_stack_ptr     = *(volatile uint32_t *)APP_START_ADDR;        /* 向量表第 0 项：初始 MSP */
    uint32_t app_reset_handle  = *(volatile uint32_t *)(APP_START_ADDR + 4); /* 向量表第 1 项：复位中断入口 */

    /* 1.1 校验栈顶地址高位是否落在 RAM 区（保留 16KB ~ 64KB 配置兼容性） */
    if ((app_stack_ptr & 0xFFFF0000) != STACK_ADDR)
    {
        printf("stack addr error\n");
        return 1;
    }

    /* 1.2 校验复位向量是否落在 APP 区范围内 */
    if (app_reset_handle < APP_START_ADDR || app_reset_handle > APP_END_ADDR)
    {
        printf("reset handle error\n");
        return 1;
    }

    /* 2. 注销 Bootloader 运行时状态 */
    __disable_irq();                /* 关闭全局中断 */
    HAL_DeInit();                   /* 注销 HAL（恢复外设默认状态） */

    /* 3. 切换到 APP 运行上下文 */
    __set_MSP(app_stack_ptr);       /* 设置主栈指针 */
    SCB->VTOR = APP_START_ADDR;     /* 重定向中断向量表 */

    /* 4. 跳转：跳出去后本函数后续代码不会被执行 */
    pFunc jump_to_app = (pFunc)app_reset_handle;
    jump_to_app();

    return 0;
}

/* ============================ 外部：擦除 Flash ============================ */

/**
 * @brief  按页擦除指定 FLASH 区域（外部调用）
 * @param  page_addr 起始地址（需 1KB 对齐）
 * @param  pages     擦除页数
 * @note   内部封装 Unlock/Erase/Lock，调用方无需关心 FLASH 解锁状态
 */
void Int_bootloader_erase_flash(uint32_t page_addr, uint16_t pages)
{
    HAL_FLASH_Unlock();

    FLASH_EraseInitTypeDef erase_init;
    erase_init.TypeErase   = FLASH_TYPEERASE_PAGES;
    erase_init.Banks       = FLASH_BANK_1;
    erase_init.PageAddress = page_addr;
    erase_init.NbPages     = pages;
    uint32_t page_error = 0;
    HAL_FLASHEx_Erase(&erase_init, &page_error);

    HAL_FLASH_Lock();
}