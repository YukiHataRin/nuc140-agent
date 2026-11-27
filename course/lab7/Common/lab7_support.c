/* 硬體服務共用；各小題的計算與規則仍放在各自 main.c。 */
#include "lab7_support.h"
#include <string.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "LCD.h"
#include "Seven_Segment.h"
#include "Scankey.h"
extern void lcdWriteCommand(unsigned char command);
static volatile uint32_t milliseconds;
static volatile uint8_t seg[4]={255u,255u,255u,255u}, dots;
static volatile uint8_t clear_requested, wake_requested;
static char lines[4][17];
static uint8_t candidate, stable;
static uint32_t changed_at;

void TMR0_IRQHandler(void)
{
    static uint8_t left;
    TIMER_ClearIntFlag(TIMER0);
    ++milliseconds;
    /* 先關位選才換段碼，避免上一格短暫顯示下一格的內容。 */
    CloseSevenSegment();
    if(seg[left]<10u){
        ShowSevenSegment((uint8_t)(3u-left),seg[left]);
        if(dots & (1u<<left)) PE1=0;
    }
    left=(uint8_t)((left+1u)%4u);
}

#if defined(LAB7_FAULT_DEMO)
void EINT1_IRQHandler(void)
{
    GPIO_CLR_INT_FLAG(PB,BIT15);
    /* 題目指定故意卡在中斷內；此處不能餵狗，等待硬體WDT重啟。 */
    while(1){PC12=0;CLK_SysTickDelay(100000);PC12=1;CLK_SysTickDelay(100000);}
}
#else
void EINT1_IRQHandler(void)
{
    GPIO_CLR_INT_FLAG(PB,BIT15);
    clear_requested=1u;
}
#endif

void GPAB_IRQHandler(void)
{
    uint32_t flags=PA->ISRC & (BIT0|BIT1|BIT2);
    if(flags){
        PA->ISRC=flags;
        GPIO_DisableInt(PA,0);GPIO_DisableInt(PA,1);GPIO_DisableInt(PA,2);
        wake_requested=1u;
    }
}

void Lab_Init(void)
{
    SYS_Init();
    /* WDT與按鍵去彈跳都用LIRC，明確啟動，避免依賴開機預設值。 */
    SYS_UnlockReg();CLK_EnableXtalRC(CLK_PWRCON_OSC10K_EN_Msk);
    CLK_WaitClockReady(CLK_CLKSTATUS_OSC10K_STB_Msk);SYS_LockReg();
    GPIO_SetMode(PC,BIT12|BIT13|BIT14|BIT15,GPIO_MODE_OUTPUT);
    PC12=1;PC13=1;PC14=1;PC15=1;
    OpenKeyPad();OpenSevenSegment();CloseSevenSegment();
    init_LCD();clear_LCD();
    memset(lines,0,sizeof(lines));
    GPIO_SetMode(PB,BIT15,GPIO_MODE_INPUT);
    GPIO_EnableEINT1(PB,15,GPIO_INT_FALLING);
    GPIO_SET_DEBOUNCE_TIME(GPIO_DBCLKSRC_LIRC,GPIO_DBCLKSEL_128);
    GPIO_ENABLE_DEBOUNCE(PB,BIT15);
    GPIO_CLR_INT_FLAG(PB,BIT15);
    NVIC_EnableIRQ(EINT1_IRQn);
    TIMER_Open(TIMER0,TIMER_PERIODIC_MODE,1000u);
    TIMER_ClearIntFlag(TIMER0);TIMER_EnableInt(TIMER0);
    NVIC_EnableIRQ(TMR0_IRQn);TIMER_Start(TIMER0);
}
uint32_t Lab_Millis(void){return milliseconds;}
uint8_t Lab_ReadKey(void)
{
    uint8_t raw=ScanKey();uint32_t now=Lab_Millis();
    if(raw!=candidate){candidate=raw;changed_at=now;}
    if(candidate!=stable && (uint32_t)(now-changed_at)>=20u){
        stable=candidate;
        if(stable)return stable;
    }
    return 0u;
}
uint8_t Lab_ClearPressed(void)
{
    uint8_t flag;uint32_t saved=__get_PRIMASK();
    __disable_irq();flag=clear_requested;clear_requested=0u;
    __set_PRIMASK(saved);return flag;
}
void Lab_Line(uint8_t row,const char *text)
{
    char padded[17];uint8_t i=0u;
    if(row>=4u)return;
    while(i<16u && text[i]){padded[i]=text[i];++i;}
    while(i<16u)padded[i++]=' ';
    padded[16]='\0';
    /* 文字沒變就不重畫，補空白只擦舊字，不每圈清整個LCD。 */
    if(strcmp(lines[row],padded)!=0){print_Line((int8_t)row,padded);memcpy(lines[row],padded,17u);}
}
void Lab_LCDSleep(uint8_t asleep){lcdWriteCommand(asleep?0xAE:0xAF);}
void Lab_SegBlank(void){uint8_t i;for(i=0u;i<4u;++i)seg[i]=255u;}
void Lab_SegDots(uint8_t left_dot_mask){dots=left_dot_mask;}
void Lab_SegNumber(uint16_t value)
{
    uint8_t i;uint32_t saved=__get_PRIMASK();
    __disable_irq();
    for(i=4u;i>0u;--i){seg[i-1u]=(uint8_t)(value%10u);value/=10u;}
    __set_PRIMASK(saved);
}
void Lab_EnableWatchdog(void)
{
    SYS_UnlockReg();
    /* LIRC名目10kHz：65536個週期約6.55秒；實際值依板上振盪器。 */
    WDT_Open(WDT_TIMEOUT_2POW16,WDT_RESET_DELAY_18CLK,TRUE,FALSE);
    WDT_DisableInt();
    SYS_LockReg();
}
void Lab_FeedDog(void){SYS_UnlockReg();WDT_RESET_COUNTER();SYS_LockReg();}
void Lab_ArmKeyWake(void)
{
    wake_requested=0u;
    /* 列線拉低；任一按鍵把對應欄線拉低，用GPIO中斷喚醒畫面。 */
    PA0=1;PA1=1;PA2=1;PA3=0;PA4=0;PA5=0;
    GPIO_CLR_INT_FLAG(PA,BIT0|BIT1|BIT2);
    GPIO_ENABLE_DEBOUNCE(PA,BIT0|BIT1|BIT2);
    GPIO_EnableInt(PA,0,GPIO_INT_FALLING);
    GPIO_EnableInt(PA,1,GPIO_INT_FALLING);
    GPIO_EnableInt(PA,2,GPIO_INT_FALLING);
    NVIC_EnableIRQ(GPAB_IRQn);
    /* 避免設定期間已按住的鍵沒有產生新的下降沿。 */
    if(!PA0 || !PA1 || !PA2)wake_requested=1u;
}
uint8_t Lab_WakeRequested(void){return wake_requested;}
void Lab_DisarmKeyWake(void)
{
    GPIO_DisableInt(PA,0);GPIO_DisableInt(PA,1);GPIO_DisableInt(PA,2);
    GPIO_CLR_INT_FLAG(PA,BIT0|BIT1|BIT2);
    PA0=1;PA1=1;PA2=1;PA3=1;PA4=1;PA5=1;
}
