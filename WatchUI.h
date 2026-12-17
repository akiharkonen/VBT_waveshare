#pragma once
#include "WatchFont.h"
#include "VbtEngine.h"
#include <cstdio>
#include <cstring>

namespace watch {
using watchfont::Face;
using watchfont::label;
using watchfont::button;
using watchfont::number;
using watchfont::value;
constexpr int W=410, H=502, Tile=24;
using Color=uint16_t;
constexpr Color rgb(unsigned r,unsigned g,unsigned b) { return ((r>>3)<<11)|((g>>2)<<5)|(b>>3); }
constexpr Color bg=0x0000,ink=rgb(241,246,244),soft=rgb(167,185,183),lime=rgb(192,249,102);
constexpr Color sky=rgb(126,219,209),amber=rgb(255,199,121),card=rgb(25,33,33),line=rgb(49,62,61);
struct View {
  bool network=false,connected=false,failed=false,confirm=false,touch=true;
  const char* ssid="";
  unsigned clients=0;
  const char* ip="";
  bool details=false;
  unsigned leases=0, connections=0, pages=0, error=0;
};
enum class Hit { None, Wifi, Primary, Secondary, Calibrate, Details, Mount, Exercise };
inline Hit hit(int x,int y,bool network) {
  if (!network && x>=246 && x<398 && y>=8 && y<=78) return Hit::Wifi;
  if (!network && x>=135 && x<246 && y>=8 && y<=78) return Hit::Details;
  if (!network && y>=72 && y<=112) {
    if (x>=20 && x<202) return Hit::Mount;
    if (x>=208 && x<=390) return Hit::Exercise;
  }
  if (y<396 || y>480) return Hit::None;
  if (x>=19 && x<=141) return Hit::Primary;
  if (x>=145 && x<=265) return Hit::Calibrate;
  if (x>=269 && x<=391) return Hit::Secondary;
  return Hit::None;
}

// Piirto 24 rivin kaistaleissa, ei koko ruudun puskuria tai PSRAM-riippuvuutta.
class Screen {
  alignas(4) Color pixels[W*Tile];
  int top=0, bottom=0;
  static Color blend(Color d,Color s,int a) {
    if (a==15) return s;
    const unsigned r=(((s>>11)*a+(d>>11)*(15-a)+7)/15);
    const unsigned g=((((s>>5)&63)*a+((d>>5)&63)*(15-a)+7)/15);
    const unsigned b=(((s&31)*a+(d&31)*(15-a)+7)/15);
    return (r<<11)|(g<<5)|b;
  }
  void rect(int x,int y,int w,int h,Color c,int radius=0) {
    if (y>=bottom || y+h<=top || w<=0 || h<=0) return;
    if (radius>w/2) radius=w/2;
    if (radius>h/2) radius=h/2;
    for (int j=y<top?top:y;j<bottom&&j<y+h;++j) {
      int edge=(j-y<h-1-(j-y))?j-y:h-1-(j-y);
      int inset=0;
      if (edge<radius) {
        float dy=radius-edge-0.5f;
        inset=int(radius-sqrtf(radius*radius-dy*dy)+.5f);
      }
      for (int i=(x+inset<0?0:x+inset);i<x+w-inset && i<W;++i) pixels[(j-top)*W+i]=c;
    }
  }
  static unsigned glyphIndex(const char*& p) {
    unsigned c=static_cast<unsigned char>(*p++);
    if (c==0xc3 && *p) {
      const auto c2=static_cast<unsigned char>(*p++);
      if (c2==0xa4) return 95;
      if (c2==0xb6) return 96;
      if (c2==0x84) return 97;
      if (c2==0x96) return 98;
    }
    return c>=32 && c<127 ? c-32 : '?' - 32;
  }
  static int width(const Face& face,const char* text) {
    int w=0;
    while (*text) w+=face.glyph[glyphIndex(text)].advance;
    return w;
  }
  void text(int x,int baseline,const Face& face,const char* p,Color color,bool center=false) {
    if (baseline<top-12 || baseline>bottom+83) return;
    if (center) x-=width(face,p)/2;
    while (*p) {
      const auto &g=face.glyph[glyphIndex(p)];
      const int y=baseline+g.y;
      if (y<bottom && y+g.height>top)
        for (int row=y<top?top-y:0;row<g.height && y+row<bottom;++row)
          for (int col=0;col<g.width;++col) {
            const int pos=x+col+g.x;
            if (pos<0 || pos>=W) continue;
            const int index=row*g.width+col;
            const unsigned data=face.alpha[g.offset+index/2];
            const unsigned alpha=(index&1)?data&15:data>>4;
            if (!alpha) continue;
            Color &dst=pixels[(y+row-top)*W+pos];
            dst=blend(dst,color,alpha);
          }
      x+=g.advance;
    }
  }
  void control(int x,int w,const char* title,Color background,Color fg) {
    rect(x,398,w,76,background,22);
    text(x+w/2,444,button,title,fg,true);
  }
  static void speed(char* buf,size_t len,float v,bool exists) {
    if (!exists) { snprintf(buf,len,"-");return; }
    snprintf(buf,len,"%.2f",v);
    if (char* dot=strchr(buf,'.')) *dot=',';
  }
  void webCode() {
    // QR 2-Q, http://192.168.4.1/ . Vasen sarake on vähiten merkitsevä bitti.
    static const uint32_t rows[]={
      0x1FD917Fu,0x104BB41u,0x1748B5Du,0x174195Du,0x175ED5Du,
      0x104D841u,0x1FD557Fu,0x001FD00u,0x1F456D6u,0x10C0E9Bu,
      0x1DD3C4Fu,0x09F1005u,0x1AD95E9u,0x12E1392u,0x1DB4AD5u,
      0x0AEAB9Au,0x03FF2D9u,0x1F11500u,0x195997Fu,0x131AA41u,
      0x11F735Du,0x053BA5Du,0x1338B5Du,0x0B33141u,0x18F387Fu
    };
    rect(106,91,198,198,0xffff);
    for (int y=0;y<25;++y) {
      const int y0=115+6*y;
      if (y0>=bottom || y0+6<=top) continue;
      for (int x=0;x<25;++x)
        if (rows[y]&(1u<<x)) rect(130+6*x,y0,6,6,bg);
    }
  }
  void wifi(const View &ui) {
    if (ui.connected) {
      text(205,46,button,ui.ssid,ink,true);
      char devices[54]; snprintf(devices,sizeof(devices),"Avoin verkko   /   Laitteita %u",ui.clients);
      text(205,74,label,devices,ui.clients?lime:soft,true);
      webCode();
      char url[36]; snprintf(url,sizeof(url),"http://%s/",ui.ip);
      text(205,320,button,url,sky,true);
      rect(25,338,360,45,card,16);
      char stats[64];
      if (ui.error) snprintf(stats,sizeof(stats),"%s",ui.error==431?"HTTP 431  /  Pitkät otsakkeet":"Sivun lähetys epäonnistui");
      else snprintf(stats,sizeof(stats),"IP %u     TCP %u     HTTP %u",ui.leases,ui.connections,ui.pages);
      text(205,367,label,stats,ui.error?amber:ui.pages?lime:ink,true);
    } else {
      text(205,61,value,"WI-FI",ink,true);
      rect(24,88,362,243,card,24);
      text(205,187,button,ui.failed?"Yhteysvirhe":"Wi-Fi on pois päältä",ui.failed?amber:ink,true);
      text(205,224,label,"Voit mitata ilman puhelinta.",soft,true);
      text(205,365,label,"Pidä BOOT 2 s avataksesi Wi-Fi",soft,true);
    }
    control(19,180,"Takaisin",card,ink);
    control(211,180,ui.connected?"Sammuta":"Käynnistä",ui.connected?amber:lime,bg);
  }
  void details(const vbt::Snapshot &s,const vbt::Stats &a) {
    char buf[40],val[18];
    snprintf(buf,sizeof(buf),"TOISTO %u",s.count);
    text(205,54,value,buf,lime,true);
    rect(23,82,364,214,card,22);
    const auto &last=s.reps[s.count-1];
    const char* titles[]={"Keskinopeus","Huippunopeus","Nostomatka","Nostoaika"};
    for (int i=0;i<4;i++) {
      const int y=123+49*i;
      text(41,y,label,titles[i],soft);
      if (i<2) {
        speed(val,sizeof(val),i==0?last.mean:last.peak,true);
        snprintf(buf,sizeof(buf),"%s m/s",val);
      } else if (i==2) snprintf(buf,sizeof(buf),"%.0f cm",last.travel*100);
      else {
        speed(val,sizeof(val),last.duration,true);
        snprintf(buf,sizeof(buf),"%s s",val);
      }
      text(369-width(button,buf),y,button,buf,ink);
    }
    unsigned slowest=0;
    for (unsigned i=1;i<s.count;++i)
      if (s.reps[i].mean<s.reps[slowest].mean) slowest=i;
    snprintf(buf,sizeof(buf),"Nopein #%u",a.fastest+1);
    text(113,333,label,buf,soft,true);
    snprintf(buf,sizeof(buf),"Hitain #%u",slowest+1);
    text(297,333,label,buf,soft,true);
    speed(buf,sizeof(buf),a.best,true);text(113,367,value,buf,sky,true);
    speed(buf,sizeof(buf),s.reps[slowest].mean,true);text(297,367,value,buf,ink,true);
    rect(29,398,352,76,card,24);
    text(205,444,button,"Takaisin",ink,true);
  }
  void mainView(const vbt::Snapshot &s,const vbt::Stats &a,const View &ui) {
    using vbt::State;
    for (int i=0;i<3;++i) rect(32+11*i,45-7*i,7,12+7*i,lime,3);
    text(74,55,value,"VBT",ink);
    if (s.count) {
      rect(142,16,104,53,card,25);
      text(194,50,button,"Tiedot",ink,true);
    }
    rect(256,16,128,53,card,25);
    rect(276,37,11,11,ui.connected?lime:ui.failed?amber:soft,5);
    text(300,50,button,"Wi-Fi",ink);

    rect(20,74,182,34,card,14);
    rect(208,74,182,34,card,14);
    text(111,97,label,vbt::mountShortLabel(s.mount),sky,true);
    text(299,97,label,vbt::exerciseShortLabel(s.exercise),ink,true);

    const char* message="";
    Color accent=soft;
    switch(s.state) {
      case State::Missing: message="Odotetaan anturia"; accent=amber; break;
      case State::Idle: message="Valmis aloittamaan"; break;
      case State::Calibrating: message="Kalibroidaan, pidä paikallaan"; accent=amber; break;
      case State::Running: message="Mittaus käynnissä"; accent=lime; break;
      case State::Paused: message="Mittaus tauolla"; accent=amber; break;
      case State::Full: message="Sarja täynnä, tallenna CSV"; accent=amber; break;
    }
    if (!ui.touch && !s.active()) { message="Kosketus ei vastaa. Paina BOOT.";accent=amber; }
    if (ui.confirm) { message=s.count?"Poistetaanko sarjan tulokset?":"Nollataanko kalibrointi?";accent=amber; }
    text(205,127,label,message,accent,true);
    rect(20,136,370,118,card,23);
    rect(169,154,2,82,line);
    text(94,163,label,"TOISTOT",soft,true);
    text(279,163,label,"VIIMEISIN  m/s",soft,true);
    char str[24]; snprintf(str,sizeof(str),"%u",s.count);
    text(94,232,number,str,ink,true);
    speed(str,sizeof(str),a.last,s.count);
    text(279,232,number,str,lime,true);
    if (s.count) {
      const unsigned shown=s.count>14?14:s.count;
      const int step=360/14;
      const float scale=fmaxf(a.best,0.50f);
      for (unsigned k=0;k<shown;++k) {
        const unsigned i=s.count-shown+k;
        const int h=2+int(46*s.reps[i].mean/scale);
        rect(32+step*k,317-h,18,h,i==a.fastest?lime:sky,4);
      }
      rect(28,320,354,2,line);
    } else {
      rect(29,291,80,2,line);rect(301,291,80,2,line);
      text(205,297,label,"Nostonopeus",soft,true);
    }
    text(81,348,label,"Keskiarvo",soft,true);
    text(205,348,label,"Nopein",soft,true);
    text(329,348,label,"Hävikki",soft,true);
    speed(str,sizeof(str),a.average,s.count); text(81,379,value,str,ink,true);
    speed(str,sizeof(str),a.best,s.count); text(205,379,value,str,sky,true);
    if (s.count) snprintf(str,sizeof(str),"%.0f%%",a.loss);
    text(329,379,value,str,ink,true);
    if (ui.confirm) {
      control(19,180,"Peru",card,ink);
      control(211,180,"Tyhjennä",amber,bg);
    } else {
      const char* action=s.state==State::Calibrating?"Peru":s.state==State::Running?"Tauko":
                         s.state==State::Paused?"Jatka":"Aloita";
      const bool available=s.active()||s.canStart();
      const bool canCal=s.state!=State::Missing && s.state!=State::Calibrating;
      control(19,122,action,available?lime:card,available?bg:soft);
      control(145,120,"Kalibroi",canCal?card:card,canCal?sky:soft);
      control(269,122,"Uusi",card,s.calibrated?ink:soft);
    }
  }
public:
  template<class Output>
  void render(const vbt::Snapshot &s,const View &ui,Output &out) {
    const vbt::Stats stats(s);
    for (top=0;top<H;top+=Tile) {
      bottom=top+Tile>H?H:top+Tile;
      memset(pixels,0,sizeof(pixels));
      if (ui.network) wifi(ui);
      else if (ui.details && s.count) details(s,stats);
      else mainView(s,stats,ui);
      out.draw16bitRGBBitmap(0,top,pixels,W,bottom-top);
    }
  }
};
} // namespace watch