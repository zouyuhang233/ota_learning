/**
  ******************************************************************************
  * @file    : w25q16.h
  * @brief   : W25Q16 SPI NOR Flash 驱动头文件（2MB / 16Mbit）
  * @芯片    : W25Q16（指令集兼容 W25Q32/W25Q64 等华邦系列）
  * @总线    : SPI3（CubeMX 已配置：主模式 / 18MHz / PB3·PB4·PB5）
  * @片选    : PA15（CubeMX 已配置 GPIO_Output，网络标号 F_CS）
  * @存储结构 : 32 块 × 64KB；每块 16 扇区 × 4KB；每扇区 16 页 × 256B
  * @擦写规则 : 擦除最小 4KB（扇区），写入最小 256B（页），读取无限制
  ******************************************************************************
  */

#ifndef __W25Q16_H
#define __W25Q16_H

#include "main.h"

/* ==================== 容量参数 ==================== */
#define W25Q16_PAGE_SIZE       256      /* 页大小 256B，页编程一次最多 256B */
#define W25Q16_SECTOR_SIZE     4096     /* 扇区大小 4KB，擦除最小单位 */
#define W25Q16_BLOCK_SIZE      65536    /* 块大小 64KB */
#define W25Q16_TOTAL_SIZE      0x200000 /* 总容量 2MB */

/* ==================== SPI 与引脚（由 CubeMX 生成，此处仅作引用） ==================== */
extern SPI_HandleTypeDef hspi3;         /* 定义于 Core/Src/spi.c */
#define W25Q16_SPI        &hspi3

#define W25Q16_CS_GPIO    GPIOA         /* PA15 片选（gpio.c 已初始化） */
#define W25Q16_CS_PIN     GPIO_PIN_15

/* CS 片选操作（BSRR/BRR 直操） */
#define W25Q16_CS_LOW()   (W25Q16_CS_GPIO->BRR  = W25Q16_CS_PIN)
#define W25Q16_CS_HIGH()  (W25Q16_CS_GPIO->BSRR = W25Q16_CS_PIN)

/* ==================== 指令集（命令码） ==================== */
#define W25X_WriteEnable       0x06   /* 写使能 */
#define W25X_WriteDisable      0x04   /* 写禁止 */
#define W25X_ReadStatusReg     0x05   /* 读状态寄存器 1 */
#define W25X_WriteStatusReg    0x01   /* 写状态寄存器 1 */
#define W25X_ReadData          0x03   /* 读数据 */
#define W25X_FastReadData      0x0B   /* 快速读（带 dummy） */
#define W25X_PageProgram       0x02   /* 页编程（写数据） */
#define W25X_SectorErase       0x20   /* 扇区擦除 4KB */
#define W25X_BlockErase        0xD8   /* 块擦除 64KB */
#define W25X_ChipErase         0xC7   /* 全片擦除 */
#define W25X_ReadJEDEC_ID      0x9F   /* 读 JEDEC ID（3 字节） */
#define W25X_PowerDown         0xB9   /* 掉电 */
#define W25X_PowerUp           0xAB   /* 唤醒 */

/* W25Q16 标准 JEDEC ID：0xEF(华邦制造商) + 0x40(SPI 类型) + 0x15(16Mbit 容量) */
#define W25Q16_JEDEC_ID        0xEF4015

/* ==================== 对外 API ==================== */

/**
  * @brief  初始化 W25Q16 驱动
  * @note   SPI3 与 PA15 已由 CubeMX 在 main() 中初始化（MX_SPI3_Init / MX_GPIO_Init），
  *         本函数仅做上电唤醒 + 首次读 ID 校验，可安全重复调用
  * @retval 0 成功（读到合法 ID）；1 失败（无响应或 ID 不匹配）
  */
uint8_t W25Q16_Init(void);

/**
  * @brief  读取 JEDEC ID
  * @retval 3 字节 ID（制造商<<16 | 类型<<8 | 容量），如 0xEF4015
  */
uint32_t W25Q16_ReadJEDECID(void);

/**
  * @brief  连续读取数据（长度无限制）
  * @param  addr 24 位起始地址（0 ~ 0x1FFFFF）
  * @param  buf  接收缓冲区
  * @param  len  读取字节数
  */
void W25Q16_ReadData(uint32_t addr, uint8_t *buf, uint32_t len);

/**
  * @brief  擦除 4KB 扇区（内部自动写使能 + 等待忙）
  * @param  addr 扇区内任意地址（按 4KB 对齐）
  */
void W25Q16_EraseSector(uint32_t addr);

/**
  * @brief  全片擦除（2MB，耗时数秒，慎用）
  */
void W25Q16_EraseChip(void);

/**
  * @brief  页编程：写一页（len ≤ 256 且不可跨页）
  * @param  addr 起始地址（建议 256B 对齐，未对齐也可但不可跨页）
  * @param  buf  待写数据
  * @param  len  写入长度（≤ 256）
  */
void W25Q16_WritePage(uint32_t addr, const uint8_t *buf, uint16_t len);

/**
  * @brief  连续写入：自动跨页拆分，任意长度
  * @warning NOR Flash 只能 1→0，写入前必须先擦除目标扇区！
  * @param  addr 起始地址
  * @param  buf  待写数据
  * @param  len  写入字节数
  */
void W25Q16_WriteData(uint32_t addr, const uint8_t *buf, uint32_t len);

/**
  * @brief  等待内部写/擦完成（轮询状态寄存器 WIP 位）
  */
void W25Q16_WaitBusy(void);

/**
  * @brief  写使能（内部使用，写/擦命令前必须调用）
  */
void W25Q16_WriteEnable(void);

/**
  * @brief  读写自检：初始化 → 读 JEDEC ID → 擦扇区0 → 写/读回比对
  * @note   通过 printf 串口输出结果（115200-8N1）
  */
void W25Q16_Test(void);

#endif /* __W25Q16_H */