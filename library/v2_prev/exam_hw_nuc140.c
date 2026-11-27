/* exam_hw_nuc140.c -- board port: uses Common/lab_support.c (Timer0 1ms + 7-seg scan, Timer1 tone, EINT1 PB15). */
#include "exam_hw.h"
#include "lab_support.h"
#include "lab_frame.h"
#include "NUC100Series.h"
#include "Scankey.h"
extern unsigned char Font8x16[];
extern void lcdWriteCommand(unsigned char command);

void hw_lcd_sleep(int on) { lcdWriteCommand(on ? 0xAEu : 0xAFu); }

void hw_init(void) { Lab_Init(1u, 1u); }
uint32_t hw_ms(void) { uint32_t n = Lab_Millis(); Lab_Service(n); return n; }
int hw_scan_key(void) { return (int)ScanKey(); }
int hw_take_pb15(void) { return (int)Lab_TakePB15(); }
int hw_pb15_down(void) { return PB15 == 0; }
void hw_leds_left(int bits) { Lab_LEDMask((uint8_t)(bits & 0xF)); }
void hw_rgb(int r, int g, int b)
{
    Lab_RGBMask((uint8_t)((r ? RGB_RED : 0u) | (g ? RGB_GREEN : 0u) | (b ? RGB_BLUE : 0u)));
}
void hw_seg_raw(int pos, int segs)
{
    static const uint8_t pe_bit[7] = {3u, 4u, 0u, 5u, 6u, 2u, 7u}; /* a b c d e f g -> PE pin */
    uint8_t pat = 0xFFu; int i;
    if (pos < 0 || pos > 3) return;
    for (i = 0; i < 7; i++) if (segs & (1 << i)) pat &= (uint8_t)~(1u << pe_bit[i]);
    Seg_SetRaw((uint8_t)pos, pat);
}
void hw_seg_dot(int pos, int on) { if (pos >= 0 && pos < 4) Seg_SetDot((uint8_t)pos, (uint8_t)(on ? 1u : 0u)); }
void hw_seg(int pos, int digit) { Seg_Set((uint8_t)pos, digit < 0 ? SEG_BLANK : (uint8_t)digit); }
void hw_tone(int hz, int ms) { Tone_Play((uint16_t)hz, (uint32_t)ms); }
void hw_tone_stop(void) { Tone_Stop(); }

/* ---------------- Lab8: VR1 on ADC7 (PA7), PWM1 CH0 (PWM4) on PB11 ---------------- */
static int adc_mask, adc_last[8], pwm_ready, pwm_cur, pwm_duty = 90;
int hw_adc(int ch)
{
    if (ch < 0 || ch > 7) return 0;
    if (!(adc_mask & (1 << ch))) {
        if (!adc_mask) {
            SYS_UnlockReg();
            CLK_EnableModuleClock(ADC_MODULE);
            CLK_SetModuleClock(ADC_MODULE, CLK_CLKSEL1_ADC_S_HXT, CLK_CLKDIV_ADC(1));
            SYS_LockReg();
        }
        adc_mask |= 1 << ch;
        SYS_UnlockReg();
        SYS->GPA_MFP |= (1UL << ch);                      /* PA.ch -> ADCch */
        if (ch == 6) { SYS->ALT_MFP &= ~SYS_ALT_MFP_PA6_Msk; SYS->ALT_MFP1 &= ~SYS_ALT_MFP1_PA6_Msk; }
        if (ch == 7) { SYS->ALT_MFP &= ~SYS_ALT_MFP_PA7_Msk; SYS->ALT_MFP1 &= ~SYS_ALT_MFP1_PA7_Msk; }
        SYS_LockReg();
        GPIO_SetMode(PA, (uint32_t)(1UL << ch), GPIO_PMD_INPUT);
        GPIO_DISABLE_DIGITAL_PATH(PA, (uint32_t)(1UL << ch));
        ADC_STOP_CONV(ADC);
        ADC_Open(ADC, ADC_ADCR_DIFFEN_SINGLE_END, ADC_ADCR_ADMD_CONTINUOUS, (uint32_t)adc_mask);   /* continuous scan of every enabled channel */
        ADC_POWER_ON(ADC);
        ADC_START_CONV(ADC);
        adc_last[ch] = 2048;
    }
    if (ADC_IS_DATA_VALID(ADC, (uint32_t)ch)) adc_last[ch] = (int)(ADC_GET_CONVERSION_DATA(ADC, (uint32_t)ch) & 0xFFFu);
    return adc_last[ch];
}
int hw_vr(void) { return hw_adc(7); }
void hw_pwm(int hz)
{
    if (!pwm_ready) {
        SYS_UnlockReg();
        CLK_SetModuleClock(PWM45_MODULE, CLK_CLKSEL2_PWM45_S_HXT | CLK_CLKSEL2_PWM45_EXT_HXT, 0);
        CLK_EnableModuleClock(PWM45_MODULE);
        SYS_LockReg();
        pwm_ready = 1;
    }
    if (hz <= 0) {
        SYS_UnlockReg();
        SYS->GPB_MFP &= ~SYS_GPB_MFP_PB11_Msk;            /* PB11 back to GPIO */
        SYS->ALT_MFP &= ~SYS_ALT_MFP_PB11_PWM4;
        SYS_LockReg();
        PWM_DisableOutput(PWM1, 0x1u);
        PWM_ForceStop(PWM1, 0x1u);
        PB11 = 1;                                          /* buzzer off (active low) */
        pwm_cur = 0;
        return;
    }
    Tone_Stop();                                           /* Timer1 square wave must not fight the PWM pin */
    PWM_ConfigOutputChannel(PWM1, PWM_CH0, (uint32_t)hz, (uint32_t)pwm_duty);   /* default 90 = same duty as the Lab8 PWM_Music sample */
    if (!pwm_cur) {
        PWM_EnableOutput(PWM1, 0x1u);
        PWM_Start(PWM1, 0x1u);
        SYS_UnlockReg();
        SYS->ALT_MFP |= SYS_ALT_MFP_PB11_PWM4;
        SYS->GPB_MFP |= SYS_GPB_MFP_PB11_PWM4;
        SYS_LockReg();
    }
    pwm_cur = hz;
}
/* RGB LED 硬體 PWM（助教 pwm_rgb 範例同一組：PWM0 CH0=PA12 藍、CH1=PA13 綠、CH2=PA14 紅，LED 低電位亮 → duty = 100 - 亮度） */
static int rgb_pwm_on;
void hw_rgb_pwm(int r, int g, int b)
{
    int v[3], i;
    if (r < 0) {
        if (!rgb_pwm_on) return;
        PWM_ForceStop(PWM0, 0x7u);
        PWM_DisableOutput(PWM0, 0x7u);
        SYS_UnlockReg();
        SYS->GPA_MFP &= ~(SYS_GPA_MFP_PA12_PWM0 | SYS_GPA_MFP_PA13_PWM1 | SYS_GPA_MFP_PA14_PWM2);
        SYS_LockReg();
        rgb_pwm_on = 0;
        return;
    }
    if (!rgb_pwm_on) {
        SYS_UnlockReg();
        CLK_SetModuleClock(PWM01_MODULE, CLK_CLKSEL1_PWM01_S_HXT, 0);
        CLK_SetModuleClock(PWM23_MODULE, CLK_CLKSEL1_PWM23_S_HXT, 0);
        CLK_EnableModuleClock(PWM01_MODULE);
        CLK_EnableModuleClock(PWM23_MODULE);
        SYS->GPA_MFP |= SYS_GPA_MFP_PA12_PWM0 | SYS_GPA_MFP_PA13_PWM1 | SYS_GPA_MFP_PA14_PWM2;
        SYS_LockReg();
    }
    v[0] = b; v[1] = g; v[2] = r;                           /* CH0 藍、CH1 綠、CH2 紅 */
    for (i = 0; i < 3; i++) {
        int bright = v[i] < 0 ? 0 : (v[i] > 255 ? 255 : v[i]);
        PWM_ConfigOutputChannel(PWM0, (uint32_t)i, 1000u, (uint32_t)(100 - bright * 100 / 255));
    }
    if (!rgb_pwm_on) { PWM_EnableOutput(PWM0, 0x7u); PWM_Start(PWM0, 0x7u); rgb_pwm_on = 1; }
}
void hw_pwm_duty(int duty)
{
    if (duty < 1) duty = 1;
    if (duty > 100) duty = 100;
    pwm_duty = duty;
    if (pwm_cur) PWM_ConfigOutputChannel(PWM1, PWM_CH0, (uint32_t)pwm_cur, (uint32_t)pwm_duty);
}
void hw_reset(void) { SYS_UnlockReg(); SYS_ResetChip(); }
uint8_t *hw_frame(void) { return lab_frame; }
const unsigned char *hw_font8x16(void) { return Font8x16; }

int main(void)
{
    exam_boot();
    for (;;) exam_poll();
}

/* ---------------- Timer2: optional periodic hardware interrupt (hwtimer_*) ---------------- */
static volatile uint32_t t2_period, t2_count, t2_pending;
void TMR2_IRQHandler(void)
{
    TIMER_ClearIntFlag(TIMER2);
    if (++t2_count >= t2_period) { t2_count = 0; t2_pending++; }
}
void hw_timer2_start(uint32_t period_ms)
{
    if (period_ms == 0u) period_ms = 1u;
    SYS_UnlockReg();
    CLK_EnableModuleClock(TMR2_MODULE);
    CLK_SetModuleClock(TMR2_MODULE, CLK_CLKSEL1_TMR2_S_HXT, 0);
    SYS_LockReg();
    t2_period = period_ms; t2_count = 0; t2_pending = 0;
    TIMER_Open(TIMER2, TIMER_PERIODIC_MODE, 1000u);      /* 1 kHz tick, count to period in the ISR */
    TIMER_ClearIntFlag(TIMER2);
    TIMER_EnableInt(TIMER2);
    NVIC_ClearPendingIRQ(TMR2_IRQn);
    NVIC_EnableIRQ(TMR2_IRQn);
    TIMER_Start(TIMER2);
}
void hw_timer2_stop(void)
{
    NVIC_DisableIRQ(TMR2_IRQn);
    TIMER_Stop(TIMER2);
    TIMER_DisableInt(TIMER2);
    t2_pending = 0;
}
int hw_timer2_take(void)
{
    uint32_t n;
    __disable_irq();
    n = t2_pending; t2_pending = 0;
    __enable_irq();
    return (int)n;
}

/* ---------------- Timer3: second optional periodic interrupt (hwtimer3_*) ---------------- */
static volatile uint32_t t3_period, t3_count, t3_pending;
void TMR3_IRQHandler(void)
{
    TIMER_ClearIntFlag(TIMER3);
    if (++t3_count >= t3_period) { t3_count = 0; t3_pending++; }
}
void hw_timer3_start(uint32_t period_ms)
{
    if (period_ms == 0u) period_ms = 1u;
    SYS_UnlockReg();
    CLK_EnableModuleClock(TMR3_MODULE);
    CLK_SetModuleClock(TMR3_MODULE, CLK_CLKSEL1_TMR3_S_HXT, 0);
    SYS_LockReg();
    t3_period = period_ms; t3_count = 0; t3_pending = 0;
    TIMER_Open(TIMER3, TIMER_PERIODIC_MODE, 1000u);
    TIMER_ClearIntFlag(TIMER3);
    TIMER_EnableInt(TIMER3);
    NVIC_ClearPendingIRQ(TMR3_IRQn);
    NVIC_EnableIRQ(TMR3_IRQn);
    TIMER_Start(TIMER3);
}
void hw_timer3_stop(void)
{
    NVIC_DisableIRQ(TMR3_IRQn);
    TIMER_Stop(TIMER3);
    TIMER_DisableInt(TIMER3);
    t3_pending = 0;
}
int hw_timer3_take(void)
{
    uint32_t n;
    __disable_irq();
    n = t3_pending; t3_pending = 0;
    __enable_irq();
    return (int)n;
}

/* ---------------- UART0 (PB0 RX / PB1 TX) or UART1 (PB4 RX / PB5 TX), RX by interrupt into a ring ---------------- */
static UART_T *u_port;
static volatile uint8_t u_rx[256];
static volatile uint16_t u_head, u_tail;
static void uart_isr(UART_T *u)
{
    while (!(u->FSR & UART_FSR_RX_EMPTY_Msk)) {
        uint8_t c = (uint8_t)u->RBR;
        uint16_t n = (uint16_t)((u_head + 1u) & 255u);
        if (n != u_tail) { u_rx[u_head] = c; u_head = n; }
    }
    u->FSR = UART_FSR_BIF_Msk | UART_FSR_FEF_Msk | UART_FSR_PEF_Msk | UART_FSR_RX_OVER_IF_Msk;   /* write 1 to clear */
}
void UART02_IRQHandler(void) { if (u_port == UART0) uart_isr(UART0); }
void UART1_IRQHandler(void) { if (u_port == UART1) uart_isr(UART1); }
void hw_uart_begin(int port, int baud)
{
    UART_T *u = port ? UART1 : UART0;
    SYS_UnlockReg();
    CLK_EnableModuleClock(port ? UART1_MODULE : UART0_MODULE);
    CLK_SetModuleClock(port ? UART1_MODULE : UART0_MODULE, CLK_CLKSEL1_UART_S_HXT, CLK_CLKDIV_UART(1));
    if (port) SYS->GPB_MFP = (SYS->GPB_MFP & ~(SYS_GPB_MFP_PB4_Msk | SYS_GPB_MFP_PB5_Msk)) | SYS_GPB_MFP_PB4_UART1_RXD | SYS_GPB_MFP_PB5_UART1_TXD;
    else      SYS->GPB_MFP = (SYS->GPB_MFP & ~(SYS_GPB_MFP_PB0_Msk | SYS_GPB_MFP_PB1_Msk)) | SYS_GPB_MFP_PB0_UART0_RXD | SYS_GPB_MFP_PB1_UART0_TXD;
    SYS_LockReg();
    u_head = u_tail = 0;
    u_port = u;
    UART_Open(u, (uint32_t)baud);
    UART_ENABLE_INT(u, UART_IER_RDA_IEN_Msk);
    NVIC_EnableIRQ(port ? UART1_IRQn : UART02_IRQn);
}
int hw_uart_rx(void)
{
    int c;
    if (u_head == u_tail) return -1;
    c = u_rx[u_tail];
    u_tail = (uint16_t)((u_tail + 1u) & 255u);
    return c;
}
void hw_uart_tx(int c)
{
    uint32_t n = 0;
    if (!u_port) return;
    while ((u_port->FSR & UART_FSR_TX_FULL_Msk) && ++n < 200000u) {}
    u_port->THR = (uint8_t)c;
}

/* ---------------- I2C1 (PA11 SCL / PA10 SDA): polled master, IRQ slave ---------------- */
static int i2c_mode;   /* 0 off, 1 master, 2 slave */
static void i2c_pins_clock(void)
{
    SYS_UnlockReg();
    CLK_EnableModuleClock(I2C1_MODULE);
    SYS->GPA_MFP |= SYS_GPA_MFP_PA10_I2C1_SDA | SYS_GPA_MFP_PA11_I2C1_SCL;
    SYS->ALT_MFP &= ~(SYS_ALT_MFP_PA10_Msk | SYS_ALT_MFP_PA11_Msk);
    SYS_LockReg();
}
static void i2c_master_init(void)
{
    if (i2c_mode) return;                 /* slave mode: master calls still work on an idle bus */
    i2c_pins_clock();
    I2C_Open(I2C1, 100000u);
    I2C_DisableInt(I2C1);
    i2c_mode = 1;
}
static int i2c_wait(void)
{
    uint32_t n = 0;
    while (!(I2C1->I2CON & I2C_I2CON_SI_Msk)) if (++n > 60000u) return -1;
    return (int)I2C_GET_STATUS(I2C1);
}
static void i2c_stop(void)
{
    uint32_t n = 0;
    I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_STO_SI | (i2c_mode == 2 ? I2C_I2CON_AA : 0u));
    while ((I2C1->I2CON & I2C_I2CON_STO_Msk) && ++n < 60000u) {}
}
static int i2c_start(uint8_t sla)
{
    int st;
    I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_STA_SI);
    st = i2c_wait();
    if (st != 0x08 && st != 0x10) return 0;
    I2C_SET_DATA(I2C1, sla);
    I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_SI);
    st = i2c_wait();
    return (sla & 1u) ? st == 0x40 : st == 0x18;
}
int hw_i2c_xfer(int dev, const uint8_t *w, int wn, uint8_t *r, int rn)
{
    int i, st, ok = 0;
    i2c_master_init();
    if (i2c_mode == 2) NVIC_DisableIRQ(I2C1_IRQn);
    do {
        if (wn > 0 || rn <= 0) {
            if (!i2c_start((uint8_t)(dev << 1))) break;
            for (i = 0; i < wn; i++) {
                I2C_SET_DATA(I2C1, w[i]);
                I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_SI);
                if (i2c_wait() != 0x28) break;
            }
            if (i < wn) break;
        }
        if (rn > 0) {
            if (!i2c_start((uint8_t)((dev << 1) | 1))) break;
            for (i = 0; i < rn; i++) {
                I2C_SET_CONTROL_REG(I2C1, i < rn - 1 ? I2C_I2CON_SI_AA : I2C_I2CON_SI);
                st = i2c_wait();
                if (st != 0x50 && st != 0x58) break;
                r[i] = (uint8_t)I2C_GET_DATA(I2C1);
            }
            if (i < rn) break;
        }
        ok = 1;
    } while (0);
    i2c_stop();
    if (i2c_mode == 2) { I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_AA); NVIC_EnableIRQ(I2C1_IRQn); }
    return ok;
}
static volatile uint16_t s_rx[64];
static volatile uint8_t s_rh, s_rt;
static uint8_t s_reply[16]; static volatile uint8_t s_reply_n, s_reply_i;
static void s_push(uint16_t v) { uint8_t n = (uint8_t)((s_rh + 1u) & 63u); if (n != s_rt) { s_rx[s_rh] = v; s_rh = n; } }
void I2C1_IRQHandler(void)
{
    uint32_t st;
    if (I2C_GET_TIMEOUT_FLAG(I2C1)) { I2C_ClearTimeoutFlag(I2C1); return; }
    st = I2C_GET_STATUS(I2C1);
    switch (st) {
    case 0x60: case 0x68: s_push(0x100); I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_SI_AA); break;   /* own SLA+W */
    case 0x80: s_push((uint16_t)I2C_GET_DATA(I2C1)); I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_SI_AA); break;
    case 0xA8: case 0xB0: s_reply_i = 0; /* fall through: own SLA+R, send first byte */
    case 0xB8: I2C_SET_DATA(I2C1, s_reply_n ? s_reply[s_reply_i < s_reply_n ? s_reply_i : s_reply_n - 1] : 0xFFu);
               s_reply_i++; I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_SI_AA); break;
    case 0x88: case 0xA0: case 0xC0: case 0xC8: I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_SI_AA); break;
    default:   I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_STO_SI | I2C_I2CON_AA); break;   /* bus error: recover */
    }
}
void hw_i2c_slave_begin(int addr)
{
    i2c_pins_clock();
    I2C_Open(I2C1, 100000u);
    I2C_SetSlaveAddr(I2C1, 0, (uint8_t)addr, 0);
    s_rh = s_rt = 0;
    I2C_EnableInt(I2C1);
    NVIC_EnableIRQ(I2C1_IRQn);
    I2C_SET_CONTROL_REG(I2C1, I2C_I2CON_AA);
    i2c_mode = 2;
}
int hw_i2c_slave_rx(void)
{
    int c;
    if (s_rh == s_rt) return -1;
    c = s_rx[s_rt];
    s_rt = (uint8_t)((s_rt + 1u) & 63u);
    return c;
}
void hw_i2c_slave_reply(const uint8_t *d, int n)
{
    int i;
    if (n > 16) n = 16;
    for (i = 0; i < n; i++) s_reply[i] = d[i];
    s_reply_n = (uint8_t)n;
}
