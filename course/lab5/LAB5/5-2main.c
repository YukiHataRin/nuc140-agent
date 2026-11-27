/* Lab5.2：方向鍵移動游標，中鍵落子；O先、X後，不可覆蓋已落子的格子。
 * 游標黑格每0.5秒切換亮暗；遊戲結束後按板子Reset重新開始。
 */
#include "lab_support.h"
#define KEY_UP 2u
#define KEY_LEFT 4u
#define KEY_CENTER 5u
#define KEY_RIGHT 6u
#define KEY_DOWN 8u
static uint8_t board[9],selected=0u,turn=1u,moves=0u,ended=0u,winner=0u;
static uint8_t cursor_on=1u;
static uint32_t blink_base=0u;
static const uint8_t wins[8][3]={{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};
static uint8_t FindWinner(void)
{
    uint8_t i,a;
    for(i=0u;i<8u;++i){a=wins[i][0];if(board[a] && board[a]==board[wins[i][1]] && board[a]==board[wins[i][2]])return board[a];}
    return 0u;
}
static void DrawMark(int16_t cx,int16_t cy,uint8_t mark,uint8_t color)
{
    int16_t a,b,r;
    if(mark==1u) {
        for(b=-7;b<=7;++b)for(a=-7;a<=7;++a){r=(int16_t)(a*a+b*b);if(r>=30 && r<=49)FB_Pixel((int16_t)(cx+a),(int16_t)(cy+b),color);}
    }
    else if(mark==2u) for(a=-7;a<=7;++a){FB_Pixel((int16_t)(cx+a),(int16_t)(cy+a),color);FB_Pixel((int16_t)(cx+a),(int16_t)(cy-a),color);}
}
static void DrawBoard(void)
{
    uint8_t i,highlight;int16_t left,top,right,bottom;
    FB_Clear();
    if(ended){FB_Text(0,0,winner==1u?"O WIN":(winner==2u?"X WIN":"Game over"));return;}
    for(i=0u;i<9u;++i) {
        left=(int16_t)((i%3u)*43u+1u);right=(i%3u==2u)?126:(int16_t)(left+40);
        top=(int16_t)((i/3u)*21u+1u);bottom=(i/3u==2u)?62:(int16_t)(top+19);
        highlight=(uint8_t)(i==selected && cursor_on);
        if(highlight)FB_Rect(left,top,(int16_t)(right-left+1),(int16_t)(bottom-top+1),1u,1u);
        DrawMark((int16_t)((left+right)/2),(int16_t)((top+bottom)/2),board[i],(uint8_t)!highlight);
    }
    FB_Rect(0,0,128,64,0u,1u);
    FB_Rect(42,0,1,64,1u,1u);FB_Rect(85,0,1,64,1u,1u);
    FB_Rect(0,21,128,1,1u,1u);FB_Rect(0,42,128,1,1u,1u);
}
static void App_Init(uint32_t now)
{
    uint8_t i;
    for(i=0u;i<9u;++i)board[i]=0u;
    selected=0u;turn=1u;moves=0u;ended=0u;winner=0u;cursor_on=1u;blink_base=now;DrawBoard();
}
static void App_Step(uint8_t key,uint32_t now)
{
    uint8_t old_selected=selected,new_cursor,dirty=0u;
    if(ended)return;
    if(key==KEY_UP && selected>=3u)selected-=3u;
    else if(key==KEY_DOWN && selected<6u)selected+=3u;
    else if(key==KEY_LEFT && selected%3u>0u)--selected;
    else if(key==KEY_RIGHT && selected%3u<2u)++selected;
    else if(key==KEY_CENTER && board[selected]==0u) {
        board[selected]=turn;++moves;winner=FindWinner();
        if(winner || moves==9u)ended=1u;
        else turn=(uint8_t)(3u-turn);
        dirty=1u;
    }
    if(selected!=old_selected){blink_base=now;dirty=1u;}
    new_cursor=(uint8_t)(((uint32_t)(now-blink_base)%1000u)<500u);
    if(new_cursor!=cursor_on){cursor_on=new_cursor;dirty=1u;}
    if(dirty)DrawBoard();
}
int main(void)
{
    uint32_t now;uint8_t key;
    Lab_Init(1u,0u);App_Init(Lab_Millis());
    while(1){now=Lab_Millis();key=Lab_KeyOnce(now);App_Step(key,now);Lab_Service(now);}
}
