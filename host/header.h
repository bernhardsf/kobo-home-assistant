// Clara Colour portrait, KOBrowser 0.1.0 at 2x. The page starts at row 90.
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
enum { WIDTH=1072, HEIGHT=1448, BAR=90, EXIT_SIZE=104 };
struct header { unsigned char *pixels; int pitch, bytes; };

static void box(struct header c,int x,int y,int w,int h,int color){
    for(int i=0;i<h;i++){
        unsigned char *p=c.pixels+(y+i)*c.pitch+x*c.bytes;
        memset(p,color,w*c.bytes);
        if(c.bytes==4)for(int j=0;j<w;j++)p[4*j+3]=255;
    }
}
#include "battery.h"
struct glyph {int width;const unsigned char *alpha;};
#include "bar-labels.h"
enum { METER=154, METER_X=WIDTH-EXIT_SIZE-METER, WIFI=64, TABS=METER_X-WIFI, WIFI_CENTER=TABS+22, MODE_X=TABS+46 };
static int hit(int x,int y){
    if(x<0 || x>=BAR || y<0 || y>=WIDTH)return -1;
    if(y<EXIT_SIZE)return 3;
    if(y<EXIT_SIZE+METER)return 4;
    if(y<EXIT_SIZE+METER+WIFI)return -1; // status only
    return (WIDTH-1-y)*3/TABS;
}
static void glyph(struct header c,int x,struct glyph g,int ink){
    for(int y=0;y<40;y++)for(int col=0;col<g.width;col++){
        int i=y*g.width+col;
        int a=(g.alpha[i/4]>>(2*(i%4)))&3;
        if(a)box(c,x+col,24+y,1,1,255-((255-ink)*a)/3);
    }
}
static void meter(struct header c,struct battery b,int x,int right){
    box(c,x,32,45,24,0);box(c,x+3,35,39,18,255);box(c,x+46,39,4,10,0);
    if(b.percent<0||b.percent>100){
        box(c,x+16,43,13,3,0);
        return;
    }
    if(b.charging){
        // A solid bolt in a white cell stays legible at every charge level.
        for(int i=0;i<18;i++)box(c,x+23-i/2+(i<9?0:7),35+i,2+(i<9?i:17-i),1,0);
    } else if(b.percent){
        box(c,x+5,37,1+34*b.percent/100,14,0);
    }
    int n=b.percent;
    right-=digits[10].width;glyph(c,right,digits[10],0);
    do{struct glyph g=digits[n%10];right-=g.width;glyph(c,right,g,0);n/=10;}while(n);
}
// Match the battery's 24-pixel height without moving any touch boundaries.
static void wifi_icon(struct header c,int online,int cx){
    for(int y=-3;y<=20;y++)for(int x=-17;x<=17;x++){
        int r=x*x+y*y;
        if(r<=10 || (abs(x)*3<=y*4 && ((r>=36 && r<81) ||
           (r>=144 && r<225) || (r>=324 && r<441))))
            box(c,cx+x,52-y,1,1,0);
    }
    if(!online)for(int i=-12;i<12;i++){
        box(c,cx+i-4,44+i,8,1,255);
        box(c,cx+i-2,44+i,4,1,0);
    }
}
static unsigned bar_language;
static void title(struct header c,int selected,struct battery b,int online,int with_badge){
    box(c,0,0,WIDTH,BAR,255);
    box(c,0,BAR-2,WIDTH,2,120);
    box(c,WIDTH-EXIT_SIZE,22,2,44,150);
    for(int i=-12;i<=12;i++){
        box(c,WIDTH-54+i,44+i,5,1,0);
        box(c,WIDTH-54+i,44-i,5,1,0);
    }
    for(int i=0;i<3;i++){
        int left=i*TABS/3,right=(i+1)*TABS/3;
        struct glyph g=tabs[bar_language*6+i+(selected==i?3:0)];
        glyph(c,(left+right-g.width)/2,g,i==selected?0:40);
        if(i==selected)box(c,left+30,BAR-5,right-left-60,5,0);
    }
    // Draw at native size. Use the blank margins for the mode badge,
    // and give the third digit at full charge an extra six pixels.
    wifi_icon(c,online,with_badge?WIFI_CENTER:TABS+WIFI/2);
    meter(c,b,with_badge?TABS+85:METER_X+12,
          WIDTH-EXIT_SIZE-(with_badge && b.percent==100?6:12));
}
