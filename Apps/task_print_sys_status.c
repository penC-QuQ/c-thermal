#include "Apps.h"

void task_print_sys_status(){
    uint8_t buffer[500];
  
    while(1){
      vTaskListTasks((char*)buffer,500);
      printf("%s\r\n",buffer);
      vTaskDelay(5000);
    }
  }