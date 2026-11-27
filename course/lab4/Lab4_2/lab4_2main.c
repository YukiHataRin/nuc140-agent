/* Lab4.2：1/2/3 選歌曲，4 清除，5 播放，6 刪最後一首。
 * 左1顯示當前歌曲；左2~左4右靠齊顯示等待歌曲，不使用0補空位。
 */
#include "lab_support.h"
#define KEY_SONG1 1u
#define KEY_SONG2 2u
#define KEY_SONG3 3u
#define KEY_CLEAR 4u
#define KEY_PLAY 5u
#define KEY_BACKSPACE 6u
#define QUEUE_CAPACITY 3u
static const uint16_t songs[3][3]={{523u,587u,659u},{659u,587u,523u},{523u,523u,523u}};
static uint8_t queue[QUEUE_CAPACITY],count=0u,current=0u,playing=0u;
static uint8_t note_index=0u,gap=0u;
static uint32_t phase_started=0u;
static void DrawQueue(void)
{
    uint8_t i;
    Seg_Clear();
    if(playing)Seg_Set(0u,current);
    for(i=0u;i<count;++i)Seg_Set((uint8_t)(4u-count+i),queue[i]);
}
static void StartNext(uint32_t now)
{
    uint8_t i;
    current=queue[0];
    for(i=1u;i<count;++i)queue[i-1u]=queue[i];
    --count;note_index=0u;gap=0u;phase_started=now;
    Tone_Play(songs[current-1u][0],200u);DrawQueue();
}
static void App_Init(void)
{
    count=0u;current=0u;playing=0u;note_index=0u;gap=0u;
    Tone_Stop();DrawQueue();
}
static void App_Step(uint8_t key,uint32_t now)
{
    uint8_t song=0u;
    if(playing) {
        /* 即使收到按鍵也不做任何操作；不能用4中止正在播放的歌曲。 */
        if((uint32_t)(now-phase_started)<200u)return;
        phase_started+=200u;
        if(!gap){Tone_Stop();gap=1u;}
        else {
            gap=0u;++note_index;
            if(note_index<3u)Tone_Play(songs[current-1u][note_index],200u);
            else if(count>0u)StartNext(now);
            else {playing=0u;current=0u;Tone_Stop();DrawQueue();Lab_KeyLock();}
        }
        return;
    }
    if(key==KEY_SONG1)song=1u;
    else if(key==KEY_SONG2)song=2u;
    else if(key==KEY_SONG3)song=3u;
    if(song && count<QUEUE_CAPACITY){queue[count++]=song;DrawQueue();}
    else if(key==KEY_CLEAR){count=0u;DrawQueue();Tone_Stop();}
    else if(key==KEY_BACKSPACE && count>0u){--count;DrawQueue();}
    else if(key==KEY_PLAY && count>0u){playing=1u;StartNext(now);}
}
int main(void)
{
    uint32_t now;uint8_t key;
    Lab_Init(0u,1u);App_Init();
    while(1){now=Lab_Millis();key=Lab_KeyOnce(now);App_Step(key,now);Lab_Service(now);}
}
