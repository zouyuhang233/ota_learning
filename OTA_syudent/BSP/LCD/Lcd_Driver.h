/**
  ******************************************************************************
  * @file    : Lcd_Driver.h
  * @brief   : 1.8寸ST7735S TFT LCD 驱动头文件
  * @屏幕    : 128×160 像素，RGB565（16位）色彩，SPI接口
  * @控制器  : ST7735S
  *
  * @接线    :
  *            LCD引脚   STM32引脚    功能
  *            ─────────────────────────────
  *            GND       GND          电源地
  *            VCC       3.3V/5V      电源
  *            SCL       PA5          SPI1_SCK（硬件SPI）
  *            SDA       PA7          SPI1_MOSI（硬件SPI）
  *            RES       PB0          复位（低电平有效）
  *            DC        PB11         数据/命令选择（高=数据，低=命令）
  *            CS        PA4          片选（低电平有效）
  *            BL        PB10         背光（高电平点亮）
  *
  * @修改记录:
  *            1. 由"标准库+软件SPI"移植为"HAL库+硬件SPI1"（PA5/PA7由SPI1复用配置，
  *               本驱动只控制 CS/DC/RST/BL 四个引脚）
  *            2. 增加 u8/u16/u32 类型定义（HAL 工程无标准库类型）
  ******************************************************************************
  */

#ifndef __LCD_DRIVER_H
#define __LCD_DRIVER_H

/* ==================== 类型定义（HAL工程无标准库 u8/u16/u32） ==================== */
#include <stdint.h>
#ifndef LCD_TYPE_DEFINED
#define LCD_TYPE_DEFINED
typedef uint8_t   u8;
typedef uint16_t  u16;
typedef uint32_t  u32;
#endif

/* ==================== 颜色定义（RGB565格式） ==================== */
/* RGB565: R(5位) G(6位) B(5位)，共16位 */
#define RED     0xf800      // 红色
#define GREEN   0x07e0      // 绿色
#define BLUE    0x001f      // 蓝色
#define WHITE   0xffff      // 白色
#define BLACK   0x0000      // 黑色
#define YELLOW  0xFFE0      // 黄色
#define GRAY0   0xEF7D      // 浅灰
#define GRAY1   0x8410      // 中灰
#define GRAY2   0x4208      // 深灰

/* ==================== GPIO端口定义 ==================== */
#define LCD_CTRLA       GPIOA       // CS所在端口
#define LCD_CTRLB       GPIOB       // RST/BL/DC所在端口

/* ==================== LCD引脚定义（HAL库GPIO_PIN_x命名） ==================== */
#define LCD_SCL         GPIO_PIN_5  // PA5  - SPI1_SCK（由SPI1复用配置）
#define LCD_SDA         GPIO_PIN_7  // PA7  - SPI1_MOSI（由SPI1复用配置）
#define LCD_CS          GPIO_PIN_4  // PA4  - 片选（低电平有效，本驱动初始化）
#define LCD_LED         GPIO_PIN_10 // PB10 - 背光控制（高电平点亮）
#define LCD_RS          GPIO_PIN_11 // PB11 - 数据/命令选择（高=数据，低=命令）
#define LCD_RST         GPIO_PIN_0  // PB0  - 复位（低电平有效）

/* ==================== GPIO置位/清零宏定义 ==================== */
/* 使用BSRR/BRR寄存器直接操作，速度比库函数快 */

/* PA端口置1 */
#define LCD_CS_SET      LCD_CTRLA->BSRR = LCD_CS      // PA4 输出高（取消片选）

/* PB端口置1 */
#define LCD_LED_SET     LCD_CTRLB->BSRR = LCD_LED     // PB10 输出高（开背光）
#define LCD_RS_SET      LCD_CTRLB->BSRR = LCD_RS      // PB11 输出高（选择数据）
#define LCD_RST_SET     LCD_CTRLB->BSRR = LCD_RST     // PB0 输出高（取消复位）

/* PA端口置0 */
#define LCD_CS_CLR      LCD_CTRLA->BRR = LCD_CS       // PA4 输出低（选中芯片）

/* PB端口置0 */
#define LCD_LED_CLR     LCD_CTRLB->BRR = LCD_LED      // PB10 输出低（关背光）
#define LCD_RST_CLR     LCD_CTRLB->BRR = LCD_RST      // PB0 输出低（复位）
#define LCD_RS_CLR      LCD_CTRLB->BRR = LCD_RS       // PB11 输出低（选择命令）

/* ==================== 函数声明 ==================== */

/**
  * @brief  初始化LCD的GPIO引脚（CS=PA4, RST=PB0, DC=PB11, BL=PB10 设为推挽输出）
  * @note   PA5/PA7 已由 SPI1 的 MspInit 配置为复用推挽，无需在此配置
  */
void LCD_GPIO_Init(void);

/**
  * @brief  向LCD写入一个字节命令（8位）
  * @param  Index: 命令字（如0x11=退出睡眠，0x29=开显示）
  * @note   DC=低电平表示命令，CS拉低→发送数据→CS拉高
  */
void Lcd_WriteIndex(u8 Index);

/**
  * @brief  向LCD写入一个字节数据（8位）
  * @param  Data: 数据字节
  * @note   DC=高电平表示数据，CS拉低→发送数据→CS拉高
  */
void Lcd_WriteData(u8 Data);

/**
  * @brief  向LCD写入寄存器（命令+数据）
  * @param  Index: 寄存器地址（命令）
  * @param  Data:  写入的值
  */
void Lcd_WriteReg(u8 Index, u8 Data);

/**
  * @brief  复位LCD（RES引脚拉低100ms再拉高）
  */
void Lcd_Reset(void);

/**
  * @brief  LCD完整初始化（含GPIO初始化、复位、ST7735S寄存器配置）
  * @note   初始化后屏幕为竖屏模式，白色背景，背光开启
  */
void Lcd_Init(void);

/**
  * @brief  全屏清屏
  * @param  Color: 填充颜色（RGB565格式，如WHITE=0xFFFF）
  */
void Lcd_Clear(u16 Color);

/**
  * @brief  设置显示起始点
  * @param  x: X坐标 (0~127)
  * @param  y: Y坐标 (0~159)
  */
void Lcd_SetXY(u16 x, u16 y);

/**
  * @brief  在指定坐标画一个点
  * @param  x:    X坐标
  * @param  y:    Y坐标
  * @param  Data: 像素颜色（RGB565）
  */
void Gui_DrawPoint(u16 x, u16 y, u16 Data);

/**
  * @brief  读取指定坐标的像素颜色
  * @param  x: X坐标
  * @param  y: Y坐标
  * @retval 像素颜色值（RGB565）
  */
unsigned int Lcd_ReadPoint(u16 x, u16 y);

/**
  * @brief  设置绘图窗口区域（后续写入自动换行）
  * @param  x_start: 左上角X坐标
  * @param  y_start: 左上角Y坐标
  * @param  x_end:   右下角X坐标
  * @param  y_end:   右下角Y坐标
  */
void Lcd_SetRegion(u16 x_start, u16 y_start, u16 x_end, u16 y_end);

/**
  * @brief  向LCD写入16位数据（RGB565像素值）
  * @param  Data: 16位颜色数据，先发高8位，再发低8位
  */
void LCD_WriteData_16Bit(u16 Data);

#endif /* __LCD_DRIVER_H */
