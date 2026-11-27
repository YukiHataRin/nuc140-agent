/* 共用硬體工具：遊戲規則仍在各小題 main.c，不需修改原廠 Library。 */
#include "lab_support.h"
#include <string.h>
#include "NUC100Series.h"
#include "MCU_init.h"
#include "SYS_init.h"
#include "LCD.h"
#include "Seven_Segment.h"
#include "Scankey.h"
#include "timer.h"
extern unsigned char Font8x16[];
extern void lcdSetAddr(uint8_t page, uint8_t column);
extern void lcdWriteData(uint8_t data);
static volatile uint32_t milliseconds;
static volatile uint8_t scan_enabled, tone_active;
static volatile uint8_t seg_digits[4] = {255u,255u,255u,255u};
static uint32_t tone_started, tone_duration;
static uint8_t lcd_enabled, key_locked;
static uint8_t frame[1024], sent_frame[1024];

void SysTick_Handler(void)
{
    static uint8_t left = 0u;
    ++milliseconds;
    if (scan_enabled) {
        CloseSevenSegment();
        if (seg_digits[left] < 10u) ShowSevenSegment((uint8_t)(3u-left), seg_digits[left]);
        left = (uint8_t)((left+1u)%4u);
    }
}

void TMR1_IRQHandler(void)
{
    TIMER_ClearIntFlag(TIMER1);
    if (tone_active) PB11 = !PB11;
}

void Tone_Stop(void)
{
    NVIC_DisableIRQ(TMR1_IRQn);
    TIMER_Stop(TIMER1);
    TIMER_DisableInt(TIMER1);
    TIMER_ClearIntFlag(TIMER1);
    NVIC_ClearPendingIRQ(TMR1_IRQn);
    tone_active = 0u;
    PB11 = 1; /* 停音時要明確回到高電位。 */
}

void Tone_Play(uint16_t frequency, uint32_t duration_ms)
{
    Tone_Stop();
    if (frequency == 0u || duration_ms == 0u) return;
    tone_started = Lab_Millis(); tone_duration = duration_ms;
    /* 每半週期翻轉 PB11，一個完整聲波需要兩次翻轉。 */
    TIMER_Open(TIMER1, TIMER_PERIODIC_MODE, (uint32_t)frequency*2u);
    TIMER_ClearIntFlag(TIMER1);
    NVIC_ClearPendingIRQ(TMR1_IRQn);
    tone_active = 1u;
    TIMER_EnableInt(TIMER1);
    NVIC_EnableIRQ(TMR1_IRQn);
    TIMER_Start(TIMER1);
}

uint32_t Lab_Millis(void) { return milliseconds; }
void Seg_Set(uint8_t left_index, uint8_t digit)
{
    if (left_index < 4u) seg_digits[left_index] = digit < 10u ? digit : SEG_BLANK;
}
void Seg_Clear(void)
{
    uint8_t i;
    for (i=0u;i<4u;++i) seg_digits[i]=SEG_BLANK;
}

void Lab_Init(uint8_t use_lcd, uint8_t use_seven)
{
    SYS_Init();
    GPIO_SetMode(PB, BIT11, GPIO_MODE_OUTPUT);
    PB11=1;
    SYS_UnlockReg();
    CLK_EnableModuleClock(TMR1_MODULE);
    CLK_SetModuleClock(TMR1_MODULE, CLK_CLKSEL1_TMR1_S_HXT, 0);
    SYS_LockReg();
    Tone_Stop(); OpenKeyPad();
    scan_enabled=0u; lcd_enabled=use_lcd;
    OpenSevenSegment(); CloseSevenSegment(); Seg_Clear();
    if (use_lcd) { init_LCD(); clear_LCD(); }
    memset(frame,0,sizeof(frame)); memset(sent_frame,0,sizeof(sent_frame));
    milliseconds=0u; scan_enabled=use_seven;
    SystemCoreClockUpdate();
    if (SysTick_Config(SystemCoreClock/1000u) != 0u) { while(1) {} }
    /* SysTick 啟用之後不可再使用 CLK_SysTickDelay。 */
}

void Lab_KeyLock(void) { key_locked=1u; }
uint8_t Lab_KeyOnce(uint32_t now)
{
    static uint8_t candidate=0u, stable=0u, held=0u;
    static uint32_t changed=0u;
    uint8_t raw=ScanKey();
    if (raw!=candidate) { candidate=raw; changed=now; }
    if ((uint32_t)(now-changed)<20u) return 0u;
    if (candidate==0u) { stable=0u; held=0u; key_locked=0u; return 0u; }
    if (candidate!=stable) {
        stable=candidate;
        if (!held) { held=1u; if (!key_locked) return stable; }
    }
    return 0u;
}

void FB_Clear(void) { memset(frame,0,sizeof(frame)); }
void FB_Pixel(int16_t x, int16_t y, uint8_t black)
{
    uint16_t index; uint8_t bit;
    if (x<0 || x>=128 || y<0 || y>=64) return;
    index=(uint16_t)(x+(y/8)*128); bit=(uint8_t)(1u<<(y%8));
    if (black) frame[index]|=bit; else frame[index]&=(uint8_t)~bit;
}
void FB_Rect(int16_t x,int16_t y,int16_t width,int16_t height,uint8_t filled,uint8_t black)
{
    int16_t dx,dy;
    for(dy=0;dy<height;++dy) for(dx=0;dx<width;++dx)
        if(filled || dx==0 || dy==0 || dx==width-1 || dy==height-1)
            FB_Pixel((int16_t)(x+dx),(int16_t)(y+dy),black);
}
void FB_Text(int16_t x,int16_t y,const char *text)
{
    uint8_t c,dx,dy;
    while(*text && x+8<=128) {
        c=(uint8_t)*text++; if(c<32u || c>126u)c='?';
        for(dy=0u;dy<16u;++dy)for(dx=0u;dx<8u;++dx)
            FB_Pixel((int16_t)(x+dx),(int16_t)(y+dy),
                (uint8_t)((Font8x16[(c-32u)*16u+dx+(dy/8u)*8u]>>(dy%8u))&1u));
        x+=8;
    }
}
void FB_Bitmap(int16_t x,int16_t y,uint8_t width,uint8_t height,const uint8_t *bitmap)
{
    uint8_t a,b;
    for(b=0u;b<height;++b)for(a=0u;a<width;++a)
        FB_Pixel((int16_t)(x+a),(int16_t)(y+b),
            (uint8_t)((bitmap[a+(b/8u)*width]>>(b%8u))&1u));
}
void Lab_Service(uint32_t now)
{
    static uint16_t cursor=0u;
    uint16_t checked,p; uint8_t sent=0u;
    /* 開始新音時時鐘可能已前進，不能用主迴圈較舊的now去減新時間。 */
    now=Lab_Millis();
    if(tone_active && (uint32_t)(now-tone_started)>=tone_duration) Tone_Stop();
    if(!lcd_enabled)return;
    /* 每圈最多送八個有變動的位元組，避免整張畫面反覆清掉重畫。 */
    for(checked=0u;checked<1024u && sent<8u;++checked) {
        p=cursor; cursor=(uint16_t)((cursor+1u)%1024u);
        if(frame[p]!=sent_frame[p]) {
            lcdSetAddr((uint8_t)(p/128u),(uint8_t)(129u-p%128u));
            lcdWriteData(frame[p]); sent_frame[p]=frame[p]; ++sent;
        }
    }
}
