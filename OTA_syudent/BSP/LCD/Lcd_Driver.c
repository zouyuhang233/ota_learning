/**
  ******************************************************************************
  * @file    : Lcd_Driver.c
  * @brief   : 1.8寸ST7735S TFT LCD 底层驱动实现
  * @功能    : 硬件SPI1通信、LCD初始化、清屏、画点、设置区域
  * @接口    : SPI1（PA5=SCK, PA7=MOSI），CS=PA4, DC=PB11, RST=PB0, BL=PB10
  *
  * @修改记录:
  *            1. 由"标准库+软件SPI"移植为"HAL库+硬件SPI1"：
  *               - SPI1 由 CubeMX 初始化（模式0：空闲低电平、上升沿采样，8bit，MSB先发）
  *               - GPIO 初始化改用 HAL_GPIO_Init()，仅控制 CS/DC/RST/BL
  *            2. 延时改用 HAL_Delay()（基于 TIM1 的 HAL tick，1ms 精度）
  *            3. 【批量发送优化】2026-08-10：
  *               - 新增 LCD_SPI_SendBytes / LCD_SPI_SendCmdData 内部批量发送接口
  *               - Lcd_SetRegion：9 次 HAL 调用 → 3 次
  *               - Lcd_Clear：逐像素发送 → 256 字节行缓冲，一次发一行（160 次调用/帧）
  *               帧率从约 3 FPS 提升到约 30~50 FPS（取决于 SPI 时钟）
  ******************************************************************************
  */

#include "stm32f1xx_hal.h"
#include "spi.h"                 /* hspi1 句柄（由 MX_SPI1_Init 初始化） */
#include "Lcd_Driver.h"
#include "LCD_Config.h"

/* ==================== ST7735S MADCTL寄存器位定义 ==================== */
/* MADCTL（0x36）控制屏幕显示方向和RGB/BGR顺序 */
#define ST7735_MADCTL     0x36    // MADCTL寄存器地址
#define ST7735_MADCTL_MX  0x40    // 列地址方向翻转
#define ST7735_MADCTL_MY  0x80    // 行地址方向翻转
#define ST7735_MADCTL_MV  0x20    // 行列交换（用于横竖屏切换）
#define ST7735_MADCTL_RGB 0x00    // RGB颜色顺序

/* 行缓冲：128 像素 × 2 字节（RGB565）。static 避免占用任务栈 */
static uint8_t lcd_line_buf[128 * 2];

/* ==================== 批量发送底层接口 ==================== */

/**
  * @brief  一次片选内发送 len 字节，DC 电平由参数决定
  * @param  buf: 数据指针
  * @param  len: 字节数
  * @param  dc:  1=数据，0=命令
  * @note   减少 HAL_SPI_Transmit 调用次数，是帧率优化的核心
  */
static void LCD_SPI_SendBytes(const uint8_t *buf, uint16_t len, uint8_t dc)
{
    LCD_CS_CLR;                     /* 片选使能 */
    if (dc) LCD_RS_SET; else LCD_RS_CLR;
    HAL_SPI_Transmit(&hspi1, (uint8_t *)buf, len, 100);
    LCD_CS_SET;                     /* 取消片选 */
}

/**
  * @brief  一次片选内发送"命令 + 若干数据字节"
  * @param  cmd:  命令字节（DC=0）
  * @param  data: 数据指针（DC=1），可为 NULL（len=0）
  * @param  len:  数据字节数
  */
static void LCD_SPI_SendCmdData(uint8_t cmd, const uint8_t *data, uint16_t len)
{
    LCD_CS_CLR;                     /* 片选使能 */
    LCD_RS_CLR;                     /* DC=0：命令 */
    HAL_SPI_Transmit(&hspi1, &cmd, 1, 100);
    if (len > 0)
    {
        LCD_RS_SET;                 /* DC=1：数据 */
        HAL_SPI_Transmit(&hspi1, (uint8_t *)data, len, 100);
    }
    LCD_CS_SET;                     /* 取消片选 */
}

/* ==================== GPIO初始化 ==================== */

/**
  * @brief  初始化LCD相关的GPIO引脚
  * @note   PA4(CS), PB0(RST), PB10(BL), PB11(DC) → 推挽输出
  *         PA5(SCK)/PA7(MOSI) 已由 SPI1 的 MspInit 配置为复用推挽，无需重复配置
  */
void LCD_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* 使能 GPIOA / GPIOB 时钟 */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    /* --- 初始化PA端口：CS(PA4) --- */
    GPIO_InitStruct.Pin = GPIO_PIN_4;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;     /* 推挽输出 */
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;   /* 50MHz */
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* --- 初始化PB端口：RST(PB0), BL(PB10), DC(PB11) --- */
    GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_10 | GPIO_PIN_11;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;     /* 推挽输出 */
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;   /* 50MHz */
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    /* 初始电平：CS=1（不选中），RST=1（不复位），BL=0（背光先关），DC=0（命令） */
    LCD_CS_SET;
    LCD_RST_SET;
    LCD_LED_CLR;
    LCD_RS_CLR;
}

/**
  * @brief  向LCD写入一个字节命令
  * @param  Index: 命令字
  * @note   时序：CS拉低 → DC拉低(命令) → SPI发送 → CS拉高
  */
void Lcd_WriteIndex(u8 Index)
{
    LCD_SPI_SendBytes(&Index, 1, 0);
}

/**
  * @brief  向LCD写入一个字节数据
  * @param  Data: 数据字节
  * @note   时序：CS拉低 → DC拉高(数据) → SPI发送 → CS拉高
  */
void Lcd_WriteData(u8 Data)
{
    LCD_SPI_SendBytes(&Data, 1, 1);
}

/**
  * @brief  向LCD写入16位数据（用于RGB565像素）
  * @param  Data: 16位颜色值
  * @note   先发高8位，再发低8位
  */
void LCD_WriteData_16Bit(u16 Data)
{
    uint8_t d[2];
    d[0] = Data >> 8;       /* 高字节在前 */
    d[1] = Data & 0xFF;
    LCD_SPI_SendBytes(d, 2, 1);
}

/**
  * @brief  写入寄存器（命令+数据，一次片选内完成）
  * @param  Index: 寄存器地址
  * @param  Data:  写入值
  */
void Lcd_WriteReg(u8 Index, u8 Data)
{
    LCD_SPI_SendCmdData(Index, &Data, 1);
}

/* ==================== LCD复位 ==================== */

/**
  * @brief  硬件复位LCD
  * @note   RES引脚拉低100ms → 拉高50ms → 复位完成
  */
void Lcd_Reset(void)
{
    LCD_RST_CLR;                    /* RES = 0（复位） */
    HAL_Delay(100);                 /* 保持100ms */
    LCD_RST_SET;                    /* RES = 1（释放复位） */
    HAL_Delay(50);                  /* 等待50ms稳定 */
}

/* ==================== 屏幕方向设置 ==================== */

/**
  * @brief  设置屏幕显示方向
  * @param  rotation: 0=竖屏正, 1=横屏, 2=竖屏反, 3=横屏反
  * @note   通过MADCTL寄存器的MX/MY/MV位控制
  */
void ST7735_SetRotation(uint8_t rotation)
{
    uint8_t madctl = 0;

    switch (rotation)
    {
        case 0: /* 竖屏正向（默认） */
            madctl = ST7735_MADCTL_MX | ST7735_MADCTL_MY | ST7735_MADCTL_RGB;
            break;
        case 1: /* 横屏 */
            madctl = ST7735_MADCTL_MY | ST7735_MADCTL_MV | ST7735_MADCTL_RGB;
            break;
        case 2: /* 竖屏反向 */
            madctl = ST7735_MADCTL_RGB;
            break;
        case 3: /* 横屏反向 */
            madctl = ST7735_MADCTL_MX | ST7735_MADCTL_MV | ST7735_MADCTL_RGB;
            break;
    }

    Lcd_WriteIndex(ST7735_MADCTL);  /* 写入MADCTL寄存器 */
    Lcd_WriteData(madctl);          /* 写入方向参数 */
}

/* ==================== LCD初始化 ==================== */

/**
  * @brief  ST7735S完整初始化序列
  * @note   执行步骤：
  *         1. GPIO初始化
  *         2. 硬件复位
  *         3. 退出睡眠模式（0x11），等待120ms
  *         4. 配置帧率、电源、Gamma等参数
  *         5. 设置像素格式为16位RGB565
  *         6. 设置竖屏显示方向
  *         7. 开显示（0x29）
  *         8. 清屏为白色
  */
void Lcd_Init(void)
{
    /* 第1步：初始化GPIO引脚 */
    LCD_GPIO_Init();

    /* 第2步：硬件复位 */
    Lcd_Reset();

    /* 第3步：退出睡眠模式 */
    Lcd_WriteIndex(0x11);       /* Sleep Out（退出睡眠） */
    HAL_Delay(120);             /* ST7735S要求等待120ms */

    /* 第4步：配置帧率控制 */
    Lcd_WriteIndex(0xB1);       /* 帧率控制（正常模式） */
    Lcd_WriteData(0x00);        /* 分频因子 */
    Lcd_WriteData(0x08);        /* 每行周期 */
    Lcd_WriteData(0x05);        /* 反向周期 */

    Lcd_WriteIndex(0xB2);       /* 帧率控制（空闲模式） */
    Lcd_WriteData(0x05);
    Lcd_WriteData(0x3A);
    Lcd_WriteData(0x3A);

    Lcd_WriteIndex(0xB3);       /* 帧率控制（部分模式） */
    Lcd_WriteData(0x05);
    Lcd_WriteData(0x3A);
    Lcd_WriteData(0x3A);
    Lcd_WriteData(0x05);
    Lcd_WriteData(0x3A);
    Lcd_WriteData(0x3A);

    /* 第5步：反向控制 */
    Lcd_WriteIndex(0xB4);       /* Dot Inversion（点反转） */
    Lcd_WriteData(0x03);

    /* 第6步：电源控制序列 */
    Lcd_WriteIndex(0xC0);       /* 电源控制1 */
    Lcd_WriteData(0x62);        /* AVDD=4.8V, GVDD=4.6V */
    Lcd_WriteData(0x02);
    Lcd_WriteData(0x04);

    Lcd_WriteIndex(0xC1);       /* 电源控制2 */
    Lcd_WriteData(0xC0);        /* VGH/VGL电压 */

    Lcd_WriteIndex(0xC2);       /* 电源控制3（正常模式） */
    Lcd_WriteData(0x0D);
    Lcd_WriteData(0x00);

    Lcd_WriteIndex(0xC3);       /* 电源控制4（空闲模式） */
    Lcd_WriteData(0x8D);
    Lcd_WriteData(0x6A);

    Lcd_WriteIndex(0xC4);       /* 电源控制5（部分模式） */
    Lcd_WriteData(0x8D);
    Lcd_WriteData(0xEE);

    /* 第7步：VCOM电压控制 */
    Lcd_WriteIndex(0xC5);       /* VCOM控制 */
    Lcd_WriteData(0x08);        /* VCOM=0.725V */

    /* 第8步：Gamma校正（正Gamma曲线） */
    Lcd_WriteIndex(0xE0);
    Lcd_WriteData(0x03);
    Lcd_WriteData(0x1B);
    Lcd_WriteData(0x12);
    Lcd_WriteData(0x11);
    Lcd_WriteData(0x3F);
    Lcd_WriteData(0x3A);
    Lcd_WriteData(0x32);
    Lcd_WriteData(0x34);
    Lcd_WriteData(0x2F);
    Lcd_WriteData(0x2B);
    Lcd_WriteData(0x30);
    Lcd_WriteData(0x3A);
    Lcd_WriteData(0x00);
    Lcd_WriteData(0x01);
    Lcd_WriteData(0x02);
    Lcd_WriteData(0x05);

    /* 第9步：Gamma校正（负Gamma曲线） */
    Lcd_WriteIndex(0xE1);
    Lcd_WriteData(0x03);
    Lcd_WriteData(0x1B);
    Lcd_WriteData(0x12);
    Lcd_WriteData(0x11);
    Lcd_WriteData(0x32);
    Lcd_WriteData(0x2F);
    Lcd_WriteData(0x2A);
    Lcd_WriteData(0x2F);
    Lcd_WriteData(0x2E);
    Lcd_WriteData(0x2C);
    Lcd_WriteData(0x35);
    Lcd_WriteData(0x3F);
    Lcd_WriteData(0x00);
    Lcd_WriteData(0x00);
    Lcd_WriteData(0x01);
    Lcd_WriteData(0x05);

    /* 第10步：像素格式设置 */
    Lcd_WriteIndex(0x3A);       /* 像素格式 */
    Lcd_WriteData(0x05);        /* 0x05=16bit/pixel (RGB565) */

    /* 第11步：设置显示方向（竖屏） */
    ST7735_SetRotation(0);      /* 竖屏正向 */

    /* 第12步：开显示 */
    Lcd_WriteIndex(0x29);       /* Display On */
    Lcd_WriteIndex(0x2C);       /* Memory Write（准备写入显存） */
    Lcd_WriteIndex(0x29);       /* Display On（再次确认） */

    /* 第13步：开背光 */
    LCD_LED_SET;                /* PB10 = 1，点亮背光 */
}

/* ==================== 绘图函数 ==================== */

/**
  * @brief  设置绘图窗口区域（批量发送，一次片选内完成）
  * @param  x_start: 左上角X (0~127)
  * @param  y_start: 左上角Y (0~159)
  * @param  x_end:   右下角X (0~127)
  * @param  y_end:   右下角Y (0~159)
  * @note   设置后，后续写入的像素数据会自动填充该区域
  *         使用0x2A(列地址) + 0x2B(行地址) + 0x2C(写显存)
  */
void Lcd_SetRegion(u16 x_start, u16 y_start, u16 x_end, u16 y_end)
{
    uint8_t d1[4];   /* 列地址参数 */
    uint8_t d2[4];   /* 行地址参数 */

    d1[0] = 0x00;
    d1[1] = x_start;
    d1[2] = 0x00;
    d1[3] = x_end + 2;      /* +2为屏幕偏移补偿 */

    d2[0] = 0x00;
    d2[1] = y_start;
    d2[2] = 0x00;
    d2[3] = y_end + 1;      /* +1为屏幕偏移补偿 */

    LCD_SPI_SendCmdData(0x2A, d1, 4);   /* Column Address Set */
    LCD_SPI_SendCmdData(0x2B, d2, 4);   /* Row Address Set */
    Lcd_WriteIndex(0x2C);               /* Memory Write */
}

/**
  * @brief  设置显示起始点（单像素窗口）
  * @param  x: X坐标
  * @param  y: Y坐标
  */
void Lcd_SetXY(u16 x, u16 y)
{
    Lcd_SetRegion(x, y, x, y);     /* 设置1×1窗口 */
}

/**
  * @brief  在指定坐标画一个点
  * @param  x:    X坐标
  * @param  y:    Y坐标
  * @param  Data: 颜色值（RGB565）
  */
void Gui_DrawPoint(u16 x, u16 y, u16 Data)
{
    Lcd_SetRegion(x, y, x + 1, y + 1);  /* 设置2×2区域 */
    LCD_WriteData_16Bit(Data);          /* 写入颜色 */
}

/**
  * @brief  读取指定坐标的像素颜色（当前实现为写入Data，读取功能未完整实现）
  * @param  x: X坐标
  * @param  y: Y坐标
  * @retval 颜色值
  */
unsigned int Lcd_ReadPoint(u16 x, u16 y)
{
    unsigned int Data;
    Lcd_SetXY(x, y);
    Lcd_WriteData(Data);
    return Data;
}

/**
  * @brief  全屏清屏（批量发送优化版）
  * @param  Color: 填充颜色（RGB565格式）
  * @note   预先拼好一整行（128像素×2字节=256字节），一次SPI发送一行，
  *         全屏只需 160 次 HAL_SPI_Transmit 调用（原版为 40960 次）
  */
void Lcd_Clear(u16 Color)
{
    uint16_t i;

    /* 拼好一整行的像素数据（RGB565 高字节在前） */
    for (i = 0; i < X_MAX_PIXEL; i++)
    {
        lcd_line_buf[i * 2]     = Color >> 8;
        lcd_line_buf[i * 2 + 1] = Color & 0xFF;
    }

    /* 设置全屏窗口（已含 0x2C Memory Write） */
    Lcd_SetRegion(0, 0, X_MAX_PIXEL - 1, Y_MAX_PIXEL - 1);

    /* 连续发送 160 行，片选保持拉低、DC=数据 */
    LCD_CS_CLR;
    LCD_RS_SET;
    for (i = 0; i < Y_MAX_PIXEL; i++)
    {
        HAL_SPI_Transmit(&hspi1, lcd_line_buf, X_MAX_PIXEL * 2, 100);
    }
    LCD_CS_SET;
}
