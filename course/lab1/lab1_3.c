//
// GPIO_LED : GPIO output to control an on-board red LED
// 
// EVB : Nu-LB-NUC140
// MCU : NUC140VE3CN

// low-active output control by GPC12

#include <stdio.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"

int main(void)
{
    SYS_Init(); 
    GPIO_SetMode(PC, BIT12, GPIO_MODE_OUTPUT);
	
    while(1) {
	  PC15 =0; // turn on LED
	  CLK_SysTickDelay(300000);	 // Delay 
	  PC15 =1; // turn off LED
			
		PC14 =0; // turn on LED
	  CLK_SysTickDelay(300000);	 // Delay 
	  PC14 =1; // turn off LED
			
		PC13=0; // turn on LED
	  CLK_SysTickDelay(300000);	 // Delay 
	  PC13 =1; // turn off LED
			
		PC12 =0; // turn on LED
	  CLK_SysTickDelay(300000);	 // Delay 
	  PC12 =1; // turn off LED	
		CLK_SysTickDelay(300000);
		
		PC15 =0; // turn on LED
		PC14 =0; // turn on LED
		PC13 =0; // turn on LED
		PC12 =0; // turn on LED
		CLK_SysTickDelay(300000);
		
		PC15 =1; // turn off LED
		PC14 =1; // turn off LED
		PC13 =1; // turn off LED
		PC12 =1; // turn off LED
		CLK_SysTickDelay(300000);
		
		PC15 =0; // turn on LED
		PC14 =0; // turn on LED
		PC13 =0; // turn on LED
		PC12 =0; // turn on LED
		CLK_SysTickDelay(300000);
		
		PC15 =1; // turn off LED
		PC14 =1; // turn off LED
		PC13 =1; // turn off LED
		CLK_SysTickDelay(300000);
	  PC12 =1; // turn off LED
			
		PC13 =0; // turn on LED
	  CLK_SysTickDelay(300000);	 // Delay 
	  PC13 =1; // turn off LED
			
		PC14=0; // turn on LED
	  CLK_SysTickDelay(300000);	 // Delay 
	  PC14 =1; // turn off LED
			
		PC15 =0; // turn on LED
	  CLK_SysTickDelay(300000);	 // Delay 
	  PC15 =1; // turn off LED	
		CLK_SysTickDelay(300000);
		
		PC15 =0; // turn on LED
		PC14 =0; // turn on LED
		PC13 =0; // turn on LED
		PC12 =0; // turn on LED
		CLK_SysTickDelay(300000);
		
		PC15 =1; // turn off LED
		PC14 =1; // turn off LED
		PC13 =1; // turn off LED
		PC12 =1; // turn off LED
		CLK_SysTickDelay(300000);
		
		PC15 =0; // turn on LED
		PC14 =0; // turn on LED
		PC13 =0; // turn on LED
		PC12 =0; // turn on LED
		CLK_SysTickDelay(300000);
		
		PC15 =1; // turn off LED
		PC14 =1; // turn off LED
		PC13 =1; // turn off LED
		PC12 =1; // turn off LED
		CLK_SysTickDelay(300000);
		}
}
