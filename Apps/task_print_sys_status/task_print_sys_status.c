#include "Apps.h"

void task_print_sys_status(){
    uint8_t buffer[200];
  
    while(1){
      vTaskListTasks((char*)buffer,200);
      printf("%s\r\n",buffer);
      vTaskDelay(2000);
    }
  }