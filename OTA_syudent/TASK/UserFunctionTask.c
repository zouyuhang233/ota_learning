#include "main.h"
#include "FreeRTOS.h"
#include "cmsis_os.h"



void LEDTask(void *argument){
while(1){

//LED1翻转
HAL_GPIO_TogglePin(GPIOF,GPIO_PIN_0);


osDelay(500);
}

}