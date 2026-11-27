#include <stdio.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"

void WDT_IRQHandler(void)
{ 
  WDT_CLEAR_TIMEOUT_INT_FLAG(); // Clear WDT interrupt flag
}

void feeddog(void){
  SYS_UnlockReg();
	WDT_RESET_COUNTER();
  SYS_LockReg();
}

void Init_WDT(void)
{
  // WDT timeout every 2^14 WDT clock, disable system reset, disable wake up system
  SYS_UnlockReg();
  WDT_Open(WDT_TIMEOUT_2POW16, 0, TRUE, TRUE);
  WDT_EnableInt();          // Enable WDT timeout interrupt
  NVIC_EnableIRQ(WDT_IRQn); // Enable Cortex-M0 NVIC WDT interrupt vector
  SYS_LockReg();
}

void Init_GPIO(void)
{
	GPIO_SetMode(PC, BIT12, GPIO_MODE_OUTPUT);
	PC12=1;
}



void EINT1_IRQHandler(void)
{
		while(1);
    GPIO_CLR_INT_FLAG(PB, BIT15);  // Clear GPIO interrupt flag
}


void Init_EXTINT(void)
{
    // Configure EINT1 pin and enable interrupt by rising and falling edge trigger
    GPIO_SetMode(PB, BIT15, GPIO_MODE_INPUT);
    GPIO_EnableEINT1(PB, 15, GPIO_INT_RISING); // RISING, FALLING, BOTH_EDGE, HIGH, LOW
    NVIC_EnableIRQ(EINT1_IRQn);

    // Enable interrupt de-bounce function and select de-bounce sampling cycle time
    GPIO_SET_DEBOUNCE_TIME(GPIO_DBCLKSRC_LIRC, GPIO_DBCLKSEL_64);
    GPIO_ENABLE_DEBOUNCE(PB, BIT15);
}


int main(void)
{		
	SYS_Init();
	Init_WDT();
	Init_GPIO();
	Init_EXTINT();
	

	while(1)
	{
		PC12=0;
		CLK_SysTickDelay(100000);
		PC12=1;
		CLK_SysTickDelay(100000);
		feeddog();
	}
}


