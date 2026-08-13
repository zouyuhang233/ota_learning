
//初始化任务
#include "InitTask.h"
#include "FreeRTOS.h"
#include "cmsis_os.h"

#include "HardwareInitTask.h"
#include "UserFunctionTask.h"



/* ============================== 任务句柄与属性 ============================== */
/* Tasks ---------------------------------------------------------------------*/


// 硬件初始化任务：负责系统硬件的外设初始化工作
osThreadId_t HardwareInitTaskHandle;
const osThreadAttr_t HardwareInitTask_attributes = {
  .name = "HardwareInitTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityHigh3,
};

//功能任务：LED
osThreadId_t LEDTaskHandle;
const osThreadAttr_t LEDTask_attributes = {
  .name = "LEDTask",
  .stack_size = 128 * 4,   /* LED翻转任务，512 字节栈足够 */
  .priority = (osPriority_t) osPriorityHigh3,
};



//一次性任务初始化
void Init_Task(void){


//硬件初始化任务
HardwareInitTaskHandle=osThreadNew(HardwareInitTask,NULL,&HardwareInitTask_attributes);
LEDTaskHandle=osThreadNew(LEDTask,NULL,&LEDTask_attributes);

}


//钩子函数1ms
void TaskTickHook(void)
{



}