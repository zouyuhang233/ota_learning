/**
  ******************************************************************************
  * @file    : w25q16.c
  * @brief   : W25Q16 SPI NOR Flash 驱动实现（SPI3 + PA15 片选）
  * @依赖    : hspi3（Core/Src/spi.c）、PA15（Core/Src/gpio.c）、printf（usart.c 已重定向）
  ******************************************************************************
  */

#include "w25q16.h"
#include <string.h>

/* ==================== 内部工具 ==================== */

/**
  * @brief  SPI3 单字节收发（读数据时发送 0xFF 以产生时钟）
  */
static uint8_t W25Q16_Transfer(uint8_t byte)
{
    uint8_t rx = 0;
    HAL_SPI_TransmitReceive(W25Q16_SPI, &byte, &rx, 1, 100);
    return rx;
}

/**
  * @brief  发送 24 位地址（A23~A0，高字节在前）
  */
static void W25Q16_SendAddr(uint32_t addr)
{
    W25Q16_Transfer((uint8_t)(addr >> 16));
    W25Q16_Transfer((uint8_t)(addr >> 8));
    W25Q16_Transfer((uint8_t)(addr));
}

/* ==================== 初始化 ==================== */

/**
  * @brief  驱动初始化：唤醒芯片 + 读 ID 校验
  * @note   SPI3/GPIO 已由 CubeMX 在 main() 中初始化，此处只做芯片级确认
  * @retval 0 成功 / 1 失败
  */
uint8_t W25Q16_Init(void)
{
    /* 退出掉电模式（若上次意外掉电） */
    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_PowerUp);
    W25Q16_CS_HIGH();

    /* 读 ID 校验 */
    if (W25Q16_ReadJEDECID() == W25Q16_JEDEC_ID)
    {
        return 0;
    }
    return 1;
}

/* ==================== 状态控制 ==================== */

/**
  * @brief  写使能（执行写/擦命令前必须调用）
  */
void W25Q16_WriteEnable(void)
{
    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_WriteEnable);
    W25Q16_CS_HIGH();
}

/**
  * @brief  等待内部写/擦完成（状态寄存器 bit0 = WIP 忙标志）
  * @note   扇区擦除约 45~400ms；页编程约 0.7~3ms
  */
void W25Q16_WaitBusy(void)
{
    uint8_t status;
    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_ReadStatusReg);
    do
    {
        status = W25Q16_Transfer(0xFF);   /* 发 0xFF 收状态字节 */
    } while (status & 0x01);              /* WIP=1 忙，WIP=0 空闲 */
    W25Q16_CS_HIGH();
}

/* ==================== 读操作 ==================== */

/**
  * @brief  读取 JEDEC ID
  * @retval 0xEF4015（W25Q16）
  */
uint32_t W25Q16_ReadJEDECID(void)
{
    uint8_t buf[3];
    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_ReadJEDEC_ID);
    buf[0] = W25Q16_Transfer(0xFF);
    buf[1] = W25Q16_Transfer(0xFF);
    buf[2] = W25Q16_Transfer(0xFF);
    W25Q16_CS_HIGH();
    return ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | buf[2];
}

/**
  * @brief  连续读数据
  * @param  addr 起始地址
  * @param  buf  接收缓冲区
  * @param  len  读取长度
  */
void W25Q16_ReadData(uint32_t addr, uint8_t *buf, uint32_t len)
{
    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_ReadData);
    W25Q16_SendAddr(addr);
    for (uint32_t i = 0; i < len; i++)
    {
        buf[i] = W25Q16_Transfer(0xFF);
    }
    W25Q16_CS_HIGH();
}

/* ==================== 擦除操作 ==================== */

/**
  * @brief  擦除 4KB 扇区
  */
void W25Q16_EraseSector(uint32_t addr)
{
    W25Q16_WriteEnable();
    W25Q16_WaitBusy();

    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_SectorErase);
    W25Q16_SendAddr(addr);
    W25Q16_CS_HIGH();

    W25Q16_WaitBusy();
}

/**
  * @brief  全片擦除（2MB，耗时数秒）
  */
void W25Q16_EraseChip(void)
{
    W25Q16_WriteEnable();
    W25Q16_WaitBusy();

    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_ChipErase);
    W25Q16_CS_HIGH();

    W25Q16_WaitBusy();
}

/* ==================== 写操作 ==================== */

/**
  * @brief  页编程：一次写 ≤256B（不可跨页）
  */
void W25Q16_WritePage(uint32_t addr, const uint8_t *buf, uint16_t len)
{
    if (len == 0) return;

    W25Q16_WriteEnable();
    W25Q16_WaitBusy();

    W25Q16_CS_LOW();
    W25Q16_Transfer(W25X_PageProgram);
    W25Q16_SendAddr(addr);
    for (uint16_t i = 0; i < len; i++)
    {
        W25Q16_Transfer(buf[i]);
    }
    W25Q16_CS_HIGH();

    W25Q16_WaitBusy();
}

/**
  * @brief  连续写入：自动跨页拆分
  * @warning 目标扇区必须先擦除（NOR 只能 1→0）
  */
void W25Q16_WriteData(uint32_t addr, const uint8_t *buf, uint32_t len)
{
    while (len > 0)
    {
        /* 本页剩余可写空间（页边界对齐处理） */
        uint16_t page_remain = (uint16_t)(W25Q16_PAGE_SIZE - (addr % W25Q16_PAGE_SIZE));
        uint16_t chunk = (len < page_remain) ? (uint16_t)len : page_remain;

        W25Q16_WritePage(addr, buf, chunk);

        addr += chunk;
        buf  += chunk;
        len  -= chunk;
    }
}

/* ==================== 读写自检 ==================== */

/**
  * @brief  自检流程：
  *         1. 读 JEDEC ID 并打印（期望 0xEF4015）
  *         2. 擦除扇区 0
  *         3. 写测试数据（含跨页边界）
  *         4. 读回比对
  * @note   输出走 printf（USART1 115200-8N1）
  */
void W25Q16_Test(void)
{
    uint8_t  tx_buf[300];
    uint8_t  rx_buf[300];
    uint32_t i;
    uint32_t id;
    uint8_t  tmp;
    HAL_StatusTypeDef hal_ret;

    printf("\r\n========== W25Q16 Test Start ==========\r\n");

    /* ============ 诊断段 1：确认 CS 引脚电平是否可被驱动 ============ */
    printf("[D1] CS pin idle level = %d (expect 1 = high)\r\n",
           HAL_GPIO_ReadPin(W25Q16_CS_GPIO, W25Q16_CS_PIN));
    W25Q16_CS_LOW();
    printf("[D1] CS pin after LOW  = %d (expect 0)\r\n",
           HAL_GPIO_ReadPin(W25Q16_CS_GPIO, W25Q16_CS_PIN));
    W25Q16_CS_HIGH();

    /* ============ 诊断段 2：0xAB 唤醒 + 读 Device ID（1 字节，W25Q16=0x15） ============ */
    printf("[D2] cmd 0xAB (Release PowerDown / Device ID) ...\r\n");
    W25Q16_CS_LOW();
    tmp = 0xAB;
    hal_ret = HAL_SPI_Transmit(W25Q16_SPI, &tmp, 1, 100);
    HAL_Delay(1);                       /* 唤醒需要 >3us，给 1ms 保险 */
    tmp = 0xFF;
    hal_ret = (hal_ret == HAL_OK) ? HAL_SPI_Receive(W25Q16_SPI, &tmp, 1, 100) : hal_ret;
    W25Q16_CS_HIGH();
    printf("[D2] SPI ret=%d, Device ID = 0x%02X (expect 0x15)\r\n", hal_ret, tmp);
    /* ============ 诊断段 3：0x90 读 Manufacturer/Device ID（2 字节，W25Q16=0xEF 0x15） ============ */
    printf("[D3] cmd 0x90 (Manufacturer/Device ID) ...\r\n");
    W25Q16_CS_LOW();
    tmp = 0x90;
    hal_ret = HAL_SPI_Transmit(W25Q16_SPI, &tmp, 1, 100);
    tmp = 0x00;
    hal_ret = (hal_ret == HAL_OK) ? HAL_SPI_Transmit(W25Q16_SPI, &tmp, 1, 100) : hal_ret;
    hal_ret = (hal_ret == HAL_OK) ? HAL_SPI_Transmit(W25Q16_SPI, &tmp, 1, 100) : hal_ret;
    hal_ret = (hal_ret == HAL_OK) ? HAL_SPI_Transmit(W25Q16_SPI, &tmp, 1, 100) : hal_ret;
    rx_buf[0] = 0xFF; rx_buf[1] = 0xFF;
    hal_ret = (hal_ret == HAL_OK) ? HAL_SPI_Receive(W25Q16_SPI, &rx_buf[0], 1, 100) : hal_ret;
    hal_ret = (hal_ret == HAL_OK) ? HAL_SPI_Receive(W25Q16_SPI, &rx_buf[1], 1, 100) : hal_ret;
    W25Q16_CS_HIGH();
    printf("[D3] SPI ret=%d, Mfr=0x%02X DevID=0x%02X (expect EF 15)\r\n",
           hal_ret, rx_buf[0], rx_buf[1]);

    /* ============ 诊断段 5：SPI3 外设寄存器状态 ============ */
    printf("[D5] SPI3->CR1 = 0x%04X (bit6 SPE=1 means SPI enabled)\r\n", SPI3->CR1);

    /* ============ 诊断段 6：MOSI/MISO 回环测试（软硬件分界） ============
     * 将 PB5(MOSI) 与 PB4(MISO) 用杜邦线短接后重新烧录/复位：
     *  - 回环读到 0xAA → SPI3 收发链路 OK，问题 100% 在 W25Q16 芯片/接线
     *  - 回环仍读 0xFF  → SPI3 外设/引脚有问题（PB4 没配好或引脚损坏）
     * 未短接时本段结果无意义，可忽略
     */
    printf("[D6] Loopback test: short PB5-MOSI to PB4-MISO first ...\r\n");
    W25Q16_CS_LOW();                        /* 环回与 CS 无关，只是保持流程一致 */
    tmp = 0xAA;
    hal_ret = HAL_SPI_Transmit(W25Q16_SPI, &tmp, 1, 100);
    tmp = 0x00;
    hal_ret = (hal_ret == HAL_OK) ? HAL_SPI_Receive(W25Q16_SPI, &tmp, 1, 100) : hal_ret;
    W25Q16_CS_HIGH();
    printf("[D6] SPI ret=%d, loopback read = 0x%02X (expect 0xAA when shorted)\r\n",
           hal_ret, tmp);

    /* ============ 1. 读 JEDEC ID ============ */
    id = W25Q16_ReadJEDECID();
    printf("[D4] JEDEC ID = 0x%06X\r\n", id);
    if (id == W25Q16_JEDEC_ID)
    {
        printf("ID check: OK (W25Q16, 2MB)\r\n");
    }
    else
    {
        printf("ID check: FAIL! expected 0x%06X\r\n", W25Q16_JEDEC_ID);
        printf("========== W25Q16 Test Abort ==========\r\n");
        return;
    }

    /* 2. 擦除扇区 0（0x000000 ~ 0x000FFF） */
    printf("Erase sector 0 ...\r\n");
    W25Q16_EraseSector(0x000000);
    memset(rx_buf, 0xAA, sizeof(rx_buf));
    W25Q16_ReadData(0x000000, rx_buf, 16);
    printf("After erase, first 16 bytes: ");
    for (i = 0; i < 16; i++) printf("%02X ", rx_buf[i]);
    printf("\r\n");

    /* 3. 写测试数据：模式填充 + 跨页边界验证（0xFF0 起写 32B 跨越页尾 0xFFF） */
    printf("Write test pattern ...\r\n");
    for (i = 0; i < sizeof(tx_buf); i++)
    {
        tx_buf[i] = (uint8_t)(i * 7 + 3);   /* 非平凡模式，便于查错 */
    }
    W25Q16_WriteData(0x000000, tx_buf, sizeof(tx_buf));       /* 常规写入 */
    W25Q16_WriteData(0x000FF0, tx_buf, 32);                   /* 跨页边界写入 */

    /* 4. 读回比对 */
    memset(rx_buf, 0x00, sizeof(rx_buf));
    W25Q16_ReadData(0x000000, rx_buf, sizeof(rx_buf));

    uint8_t ok = 1;
    for (i = 0; i < sizeof(rx_buf); i++)
    {
        if (rx_buf[i] != tx_buf[i])
        {
            if (ok) printf("Mismatch @ 0x%05X: exp %02X got %02X\r\n", (unsigned)(0x000000 + i), tx_buf[i], rx_buf[i]);
            ok = 0;
            break;
        }
    }
    if (ok)
    {
        printf("RW test: PASS (256B + cross-page 32B verified)\r\n");
    }
    else
    {
        printf("RW test: FAIL\r\n");
    }

    printf("========== W25Q16 Test Done ==========\r\n");
}