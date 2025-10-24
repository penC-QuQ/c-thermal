#include "colour.h"
#include "main.h"

void video_test(uint8_t busid);


void task_usb()
{
    
    video_test(0);
    printf("l0011\r\n");
    while(1);
}