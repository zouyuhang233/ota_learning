/**
  ******************************************************************************
  * @file    : GUI.h
  * @brief   : GUI绘图函数头文件
  * @功能    : 画线、画圆、画矩形框、显示中文/ASCII字符
  * @依赖    : Lcd_Driver.h（底层画点函数）
  * @字库    : Font.h（ASCII 16×8 + 中文16×16/24×24 字库）
  * @修改记录: 增加 u8/u16/u32 类型定义（适配HAL工程，独立引用本头文件也能编译）
  ******************************************************************************
  */

#ifndef __GUI_H
#define __GUI_H

/* ==================== 类型定义（HAL工程无标准库 u8/u16/u32） ==================== */
#include <stdint.h>
#ifndef LCD_TYPE_DEFINED
#define LCD_TYPE_DEFINED
typedef uint8_t   u8;
typedef uint16_t  u16;
typedef uint32_t  u32;
#endif

/**
  * @brief  BGR颜色格式转RGB格式
  * @param  c: BGR格式的颜色值
  * @retval RGB格式的颜色值
  */
u16 LCD_BGR2RGB(u16 c);

/**
  * @brief  画圆（Bresenham算法）
  * @param  X: 圆心X坐标
  * @param  Y: 圆心Y坐标
  * @param  R: 半径（像素）
  * @param  fc: 圆的颜色（RGB565）
  */
void Gui_Circle(u16 X, u16 Y, u16 R, u16 fc);

/**
  * @brief  画直线（Bresenham算法）
  * @param  x0,y0: 起点坐标
  * @param  x1,y1: 终点坐标
  * @param  Color: 线条颜色（RGB565）
  */
void Gui_DrawLine(u16 x0, u16 y0, u16 x1, u16 y1, u16 Color);

/**
  * @brief  画填充矩形框
  * @param  x,y: 左上角坐标
  * @param  w,h: 宽度和高度
  * @param  bc:  填充颜色
  */
void Gui_box(u16 x, u16 y, u16 w, u16 h, u16 bc);

/**
  * @brief  画3D效果矩形框
  * @param  x,y: 左上角坐标
  * @param  w,h: 宽度和高度
  * @param  mode: 0=凸起, 1=凹下, 2=平面
  */
void Gui_box2(u16 x, u16 y, u16 w, u16 h, u8 mode);

/**
  * @brief  绘制凹下的按钮效果
  * @param  x1,y1: 左上角坐标
  * @param  x2,y2: 右下角坐标
  */
void DisplayButtonDown(u16 x1, u16 y1, u16 x2, u16 y2);

/**
  * @brief  绘制凸起的按钮效果
  * @param  x1,y1: 左上角坐标
  * @param  x2,y2: 右下角坐标
  */
void DisplayButtonUp(u16 x1, u16 y1, u16 x2, u16 y2);

/**
  * @brief  显示16×16中英文混合字符串
  * @param  x,y: 起始坐标
  * @param  fc:  字体颜色（RGB565）
  * @param  bc:  背景颜色（RGB565）
  * @param  s:   字符串指针（支持ASCII+GB2312中文）
  * @note   ASCII字符宽8像素，中文字符宽16像素，行高16像素
  *         可以混合显示英文和中文，如"TXID:你好"
  */
void Gui_DrawFont_GBK16(u16 x, u16 y, u16 fc, u16 bc, u8 *s);

/**
  * @brief  显示24×24中英文混合字符串
  * @param  x,y: 起始坐标
  * @param  fc:  字体颜色
  * @param  bc:  背景颜色
  * @param  s:   字符串指针
  */
void Gui_DrawFont_GBK24(u16 x, u16 y, u16 fc, u16 bc, u8 *s);

/**
  * @brief  显示32×32大数字
  * @param  x,y: 起始坐标
  * @param  fc:  字体颜色
  * @param  bc:  背景颜色
  * @param  num: 数字索引（0~9）
  */
void Gui_DrawFont_Num32(u16 x, u16 y, u16 fc, u16 bc, u16 num);

/* ==================== 新增：常用显示函数 ==================== */

/**
  * @brief  在指定位置显示单个ASCII字符（16×8像素）
  * @param  x:    起始X坐标 (0~127)
  * @param  y:    起始Y坐标 (0~159)
  * @param  fc:   字体颜色（RGB565）
  * @param  bc:   背景颜色（RGB565，若与fc相同则背景透明）
  * @param  chr:  要显示的ASCII字符（如 'A', '0', '!'）
  * @note   字符宽8像素，高16像素。chr范围：空格(0x20)~'~'(0x7E)
  */
void LCD_ShowChar(u16 x, u16 y, u16 fc, u16 bc, char chr);

/**
  * @brief  在指定位置显示ASCII字符串（16×8字体）
  * @param  x:   起始X坐标
  * @param  y:   起始Y坐标
  * @param  fc:  字体颜色
  * @param  bc:  背景颜色
  * @param  s:   字符串指针（如 "Hello"）
  * @note   遇到换行符'\n'会自动换行，超出屏幕右边会自动换行
  */
void LCD_ShowString(u16 x, u16 y, u16 fc, u16 bc, const char *s);

/**
  * @brief  在指定位置显示无符号整数
  * @param  x:     起始X坐标
  * @param  y:     起始Y坐标
  * @param  fc:    字体颜色
  * @param  bc:    背景颜色
  * @param  num:   要显示的无符号整数（0 ~ 4294967295）
  * @param  len:   显示位数（不足补前导空格，超过则正常显示）
  * @note   例：LCD_ShowNum(10,10,RED,WHITE,123,5) → "  123"
  */
void LCD_ShowNum(u16 x, u16 y, u16 fc, u16 bc, u32 num, u8 len);

/**
  * @brief  在指定位置显示有符号整数
  * @param  x:     起始X坐标
  * @param  y:     起始Y坐标
  * @param  fc:    字体颜色
  * @param  bc:    背景颜色
  * @param  num:   要显示的有符号整数（-2147483648 ~ 2147483647）
  * @param  len:   显示位数（不含符号位，不足补前导空格）
  * @note   例：LCD_ShowSignedNum(10,10,RED,WHITE,-123,5) → " -123"
  */
void LCD_ShowSignedNum(u16 x, u16 y, u16 fc, u16 bc, int num, u8 len);

/**
  * @brief  在指定位置显示浮点数
  * @param  x:       起始X坐标
  * @param  y:       起始Y坐标
  * @param  fc:      字体颜色
  * @param  bc:      背景颜色
  * @param  num:     要显示的浮点数（支持负数）
  * @param  intLen:  整数部分位数（不含符号位）
  * @param  decLen:  小数部分位数
  * @note   例：LCD_ShowFloatNum(10,10,RED,WHITE,3.14,2,2) → " 3.14"
  *         会自动四舍五入到指定小数位
  */
void LCD_ShowFloatNum(u16 x, u16 y, u16 fc, u16 bc, float num, u8 intLen, u8 decLen);

#endif /* __GUI_H */
