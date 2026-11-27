/* Lab5.1：16x8空心長方形，按方向後持續每0.2秒移動1像素。
 * 中鍵繞中心旋轉成8x16；碰到邊界反彈並發出短音。
 */
#include "lab_support.h"
#define KEY_UP 2u
#define KEY_LEFT 4u
#define KEY_CENTER 5u
#define KEY_RIGHT 6u
#define KEY_DOWN 8u
#define MOVE_INTERVAL_MS 200u
static int16_t x=56,y=28,width=16,height=8;
static int8_t dx=0,dy=0;
static uint32_t moved_at=0u;
/* 沿用範例每個byte代表直向8點的格式，先備好橫向與旋轉後的點陣。 */
static const uint8_t horizontal[16]={0xFF,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0x81,0xFF};
static const uint8_t vertical[16]={0xFF,0x01,0x01,0x01,0x01,0x01,0x01,0xFF,0xFF,0x80,0x80,0x80,0x80,0x80,0x80,0xFF};
static void DrawRectangle(void)
{
    FB_Clear();FB_Bitmap(x,y,(uint8_t)width,(uint8_t)height,width==16?horizontal:vertical);
}
static void RotateRectangle(void)
{
    int16_t center_x=(int16_t)(x+width/2),center_y=(int16_t)(y+height/2),temp=width;
    width=height;height=temp;
    x=(int16_t)(center_x-width/2);y=(int16_t)(center_y-height/2);
    /* 靠邊旋轉時保持在畫面內，不讓繪圖寫到LCD範圍外。 */
    if(x<0)x=0;
    if(y<0)y=0;
    if(x>128-width)x=(int16_t)(128-width);
    if(y>64-height)y=(int16_t)(64-height);
}
static void App_Init(uint32_t now)
{
    x=56;y=28;width=16;height=8;dx=0;dy=0;moved_at=now;DrawRectangle();
}
static void App_Step(uint8_t key,uint32_t now)
{
    uint8_t dirty=0u,bounced=0u;
    if(key==KEY_UP){dx=0;dy=-1;moved_at=now;}
    else if(key==KEY_DOWN){dx=0;dy=1;moved_at=now;}
    else if(key==KEY_LEFT){dx=-1;dy=0;moved_at=now;}
    else if(key==KEY_RIGHT){dx=1;dy=0;moved_at=now;}
    else if(key==KEY_CENTER){RotateRectangle();dirty=1u;}
    if((dx || dy) && (uint32_t)(now-moved_at)>=MOVE_INTERVAL_MS) {
        moved_at+=MOVE_INTERVAL_MS;x=(int16_t)(x+dx);y=(int16_t)(y+dy);
        if(dx<0 && x<=0){x=0;dx=1;bounced=1u;}
        else if(dx>0 && x>=128-width){x=(int16_t)(128-width);dx=-1;bounced=1u;}
        if(dy<0 && y<=0){y=0;dy=1;bounced=1u;}
        else if(dy>0 && y>=64-height){y=(int16_t)(64-height);dy=-1;bounced=1u;}
        if(bounced)Tone_Play(880u,100u);
        dirty=1u;
    }
    if(dirty)DrawRectangle();
}
int main(void)
{
    uint32_t now;uint8_t key;
    Lab_Init(1u,0u);App_Init(Lab_Millis());
    while(1){now=Lab_Millis();key=Lab_KeyOnce(now);App_Step(key,now);Lab_Service(now);}
}
