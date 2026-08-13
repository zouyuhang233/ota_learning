//LCD
#include "Lcd_Driver.h"
#include "GUI.h"
#include "FreeRTOS.h"
#include "cmsis_os.h"


//task
void HardwareInitTask(void *argument){

//LCD初始化
Lcd_Init();
Lcd_Clear(BLACK);
 LCD_ShowString(0, 0, GREEN, BLACK, "OTA System V3.0");

/* 任务保持存活，避免函数返回 */
while(1){

    osDelay(100);
}

}