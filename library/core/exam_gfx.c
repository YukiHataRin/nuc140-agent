#include "exam_gfx.h"
#include <string.h>

#ifdef EXAM_SIM
static uint8_t s_frame[EX_FB_SIZE];
#else
#include "lab_frame.h"
#define s_frame lab_frame
#endif
static uint8_t s_ink[EX_FB_SIZE];
static int ex_iabs(int a) { return a<0 ? -a : a; }
static int ex_idx(int x, int y) { return (y/8)*EX_W+x; }
static uint8_t ex_bit(int y) { return (uint8_t)(1u << (y&7)); }

uint8_t *ex_gfx_buffer(void) { return s_frame; }
const uint8_t *ex_gfx_ink_buffer(void) { return s_ink; }
void ex_gfx_clear(uint8_t color) { memset(s_frame,color?0xff:0x00,EX_FB_SIZE); }
static void edit(uint8_t *buf,int x,int y,uint8_t on) {
    int idx; uint8_t mask;
    if(x<0 || y<0 || x>=EX_W || y>=EX_H) return;
    idx=ex_idx(x,y); mask=ex_bit(y);
    if(on) buf[idx]=(uint8_t)(buf[idx] | mask);
    else buf[idx]=(uint8_t)(buf[idx] & (uint8_t)(~mask));
}
void ex_gfx_pixel(int x,int y,uint8_t color) { edit(s_frame,x,y,color); }
uint8_t ex_gfx_get(int x,int y) {
    if(x<0 || y<0 || x>=EX_W || y>=EX_H) return 0u;
    return (uint8_t)((s_frame[ex_idx(x,y)] & ex_bit(y)) ? 1u : 0u);
}
/* Bresenham algorithm; handles both axis-aligned and sloping lines. */
static void draw_line_into(uint8_t *buf,int x0,int y0,int x1,int y1,uint8_t color) {
    int dx=ex_iabs(x1-x0),dy=-ex_iabs(y1-y0),sx=x0<x1?1:-1,sy=y0<y1?1:-1;
    int err=dx+dy,e2;
    /* Protect against mistaken huge coordinates. */
    int steps=0;
    while(steps++<32768) {
        edit(buf,x0,y0,color);
        if(x0==x1 && y0==y1) break;
        e2=2*err;
        if(e2>=dy){err+=dy;x0+=sx;}
        if(e2<=dx){err+=dx;y0+=sy;}
    }
}
void ex_gfx_line(int x0,int y0,int x1,int y1,uint8_t c) { draw_line_into(s_frame,x0,y0,x1,y1,c); }
void ex_gfx_fillrect(int x,int y,int w,int h,uint8_t c) {
    int xx,yy,xend=x+w,yend=y+h;
    if(w<=0 || h<=0) return;
    if(x<0)x=0;
    if(y<0)y=0;
    if(xend>EX_W)xend=EX_W;
    if(yend>EX_H)yend=EX_H;
    for(yy=y;yy<yend;yy++)for(xx=x;xx<xend;xx++)edit(s_frame,xx,yy,c);
}
void ex_gfx_rect(int x,int y,int w,int h,uint8_t c) {
    if(w<=0 || h<=0)return;
    ex_gfx_line(x,y,x+w-1,y,c);ex_gfx_line(x,y+h-1,x+w-1,y+h-1,c);
    ex_gfx_line(x,y,x,y+h-1,c);ex_gfx_line(x+w-1,y,x+w-1,y+h-1,c);
}
void ex_gfx_circle(int cx,int cy,int radius,uint8_t c) {
    int x=radius,y=0,err=1-radius;
    if(radius<0 || radius>512)return;
    while(x>=y){
        edit(s_frame,cx+x,cy+y,c);edit(s_frame,cx+y,cy+x,c);
        edit(s_frame,cx-y,cy+x,c);edit(s_frame,cx-x,cy+y,c);
        edit(s_frame,cx-x,cy-y,c);edit(s_frame,cx-y,cy-x,c);
        edit(s_frame,cx+y,cy-x,c);edit(s_frame,cx+x,cy-y,c);
        y++;if(err<0)err+=2*y+1;else{x--;err+=2*(y-x)+1;}
    }
}
void ex_gfx_fillcircle(int cx,int cy,int radius,uint8_t c) {
    int dy,dx;
    if(radius<0||radius>128)return;
    for(dy=-radius;dy<=radius;dy++)for(dx=-radius;dx<=radius;dx++)
        if(dx*dx+dy*dy<=radius*radius)edit(s_frame,cx+dx,cy+dy,c);
}
/* Each page is W bytes. The final page may contain padding bits. */
void ex_gfx_bitmap(int x,int y,const ExBitmap *image,int mode) {
    int sx,sy,srcidx,dx,dy;uint8_t pix;
    if(!image || !image->data || image->w==0 || image->h==0)return;
    if(image->w>512 || image->h>512)return;
    for(sy=0;sy<(int)image->h;sy++){
        dy=y+sy; if(dy<0||dy>=EX_H)continue;
        for(sx=0;sx<(int)image->w;sx++){
            dx=x+sx; if(dx<0||dx>=EX_W)continue;
            srcidx=(sy/8)*image->w+sx;
            pix=(uint8_t)((image->data[srcidx]>>(sy&7))&1u);
            if(mode==EX_BITMAP_OPAQUE)edit(s_frame,dx,dy,pix);
            else if(pix && mode==EX_BITMAP_TRANSPARENT)edit(s_frame,dx,dy,1u);
            else if(pix && mode==EX_BITMAP_XOR)edit(s_frame,dx,dy,(uint8_t)!ex_gfx_get(dx,dy));
        }
    }
}
/* 3x5 font: characters are encoded as 5 rows, 3 low bits per row. */
static const uint8_t glyphs[][5]={
/* 0..9 */
{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
{7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
/* A..Z */
{2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},
{7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},
{5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{2,5,5,5,2},
{6,5,6,4,4},{2,5,5,7,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},
{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7}
};
static void glyph(int x,int y,char c,uint8_t color) {
    uint8_t row;int dx,dy,idx=-1;
    if(c>='0' && c<='9')idx=c-'0';
    else if(c>='a' && c<='z')idx=10+c-'a';
    else if(c>='A' && c<='Z')idx=10+c-'A';
    for(dy=0;dy<5;dy++){
        row=idx>=0?glyphs[idx][dy]:0;
        if(c=='-' && dy==2)row=7;
        if(c=='_' && dy==4)row=7;
        if(c==':' && (dy==1||dy==3))row=2;
        if(c=='.' && dy==4)row=2;
        if(c=='/' && (dy==0||dy==4))row=dy==0?1:4;
        for(dx=0;dx<3;dx++)if(row & (1u<<(2-dx)))edit(s_frame,x+dx,y+dy,color);
    }
}
void ex_gfx_text(int x,int y,const char *str,uint8_t c) {
    if(!str)return;
    while(*str && x<EX_W){glyph(x,y,*str,c);str++;x+=4;}
}
void ex_gfx_crosshair(int x,int y,uint8_t color) {
    ex_gfx_line(x-5,y,x-2,y,color);ex_gfx_line(x+2,y,x+5,y,color);
    ex_gfx_line(x,y-5,x,y-2,color);ex_gfx_line(x,y+2,x,y+5,color);
    ex_gfx_circle(x,y,1,color);
}
void ex_gfx_frame_outline(void){ex_gfx_rect(0,0,EX_W,EX_H,1);}
void ex_gfx_ink_clear(void){memset(s_ink,0,EX_FB_SIZE);}
void ex_gfx_ink_pixel(int x,int y,uint8_t c){edit(s_ink,x,y,c);}
void ex_gfx_ink_line(int x0,int y0,int x1,int y1,uint8_t c){draw_line_into(s_ink,x0,y0,x1,y1,c);}
void ex_gfx_ink_erase_rect(int x,int y,int w,int h){int xx,yy;for(yy=y;yy<y+h;yy++)for(xx=x;xx<x+w;xx++)edit(s_ink,xx,yy,0);}
void ex_gfx_ink_composite(void){unsigned i;for(i=0;i<EX_FB_SIZE;i++)s_frame[i]=(uint8_t)(s_frame[i]|s_ink[i]);}
