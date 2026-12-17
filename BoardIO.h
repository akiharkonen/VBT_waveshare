// BoardIO.h
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <esp_timer.h>
#include "VbtEngine.h"

// Waveshare ESP32-S3-Touch-AMOLED-2.06, ei C6- tai 2.16-versio.
namespace board {
constexpr int Sda=15, Scl=14, TouchReset=9, TouchInt=38, Boot=0;
constexpr uint8_t TouchAddress=0x38;
constexpr int Width=410, Height=502;
constexpr int PanelCS=12, PanelClock=11, PanelReset=8;
constexpr int Data0=4, Data1=5, Data2=6, Data3=7;
constexpr bool SwapXY=false, ReverseX=false, ReverseY=false;
struct Tap { int x,y; };
inline bool readReg(uint8_t addr, uint8_t reg, uint8_t* out, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false)!=0 || Wire.requestFrom(addr,n)!=n) return false;
  for (size_t i=0;i<n;++i) out[i]=static_cast<uint8_t>(Wire.read());
  return true;
}
inline bool writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission()==0;
}
// FT3168 on samalla I2C-väylällä kuin liikeanturi. Keskeytyksessä kirjataan
// vain reuna. Kaikki Wire-kutsut suoritetaan anturitehtävässä.
static volatile uint32_t touchIrqs=0;
static void ARDUINO_ISR_ATTR onTouch() { touchIrqs=touchIrqs+1u; }

class Touch {
  bool down=false;
  unsigned released=2;
public:
  void clear() { down=false;released=2; }
  bool pressed() const { return down; }
  bool sample(Tap &tap, bool &ok) {
    // TD_STATUS, P1_XH, P1_XL, P1_YH, P1_YL.
    uint8_t b[5];
    ok=readReg(TouchAddress,0x02,b,sizeof b);
    if (!ok) return false;
    if (!(b[0]&15) || (b[1]>>6)==1) {
      if (released<2) ++released;
      if (released>=2) down=false;
      return false;
    }
    released=0;
    if (down || (b[0]&15)!=1) return false;
    int x=((b[1]&15)<<8)|b[2], y=((b[3]&15)<<8)|b[4];
    if (SwapXY) { const int tmp=x; x=y; y=tmp; }
    if (ReverseX) x=Width-1-x;
    if (ReverseY) y=Height-1-y;
    if (x<0 || y<0 || x>=Width || y>=Height) return false;
    tap={x,y};
    down=true;
    return true;
  }
};

struct TouchReport {
  unsigned edges=0,reads=0,errors=0,taps=0,resets=0,khz=400;
  bool ready=false, fault=false;
};

// GPIO9:n nollaus ei pysäytä QMI8658:n näytteenottoa.
// Lepotilassa FT3168 voi jättää lukupyynnöt kuittaamatta jaetulla väylällä.
// Ks. FT3168-datalehti 2.2 ja 2.3. Odotetaan tällöin GPIO38:n herätystä.
class TouchService {
  enum class Phase { ResetLow, WaitReady, Probe, Listen, Retry };
  Phase phase=Phase::ResetLow;
  Touch decoder;
  TouchReport info;
  uint32_t since=0,lastRead=0,seen=0,lastEvent=0;
  unsigned failed=0;
  bool waiting=false;
  void reset(uint32_t now) {
    digitalWrite(TouchReset,LOW);
    since=now; phase=Phase::ResetLow; failed=0;
    waiting=false; decoder.clear();
    info.ready=false; ++info.resets;
  }
  void retry(uint32_t now) {
    // Yksi hidastettu yritys koko yhteisellä väylällä. Ei kellotaajuuden
    // jatkuvaa vaihtamista mittausnäytteiden välillä.
    if (info.khz>100 && Wire.setClock(100000)) {
      info.khz=100;
      reset(now);
    } else {
      info.ready=false;info.fault=true;
      phase=Phase::Retry;since=now;
    }
  }
public:
  void begin() {
    pinMode(TouchInt,INPUT_PULLUP);
    pinMode(TouchReset,OUTPUT);
    attachInterrupt(digitalPinToInterrupt(TouchInt),onTouch,FALLING);
    reset(millis());
  }
  void restart() { reset(millis()); }
  const TouchReport& report() const {return info;}
  bool poll(Tap &tap) {
    const uint32_t now=millis();
    info.edges=touchIrqs;
    switch (phase) {
      case Phase::ResetLow:
        if (now-since>=10u) {
          digitalWrite(TouchReset,HIGH);
          since=now; phase=Phase::WaitReady;
        }
        return false;
      case Phase::WaitReady:
        if (now-since<110u) return false;
        phase=Phase::Probe; lastRead=now-20u;
        break;
      case Phase::Retry:
        if (now-since>=5000u) reset(now);
        return false;
      case Phase::Probe: case Phase::Listen: break;
    }
    if (phase==Phase::Probe) {
      if (now-lastRead<20u) return false;
      lastRead=now;
      uint8_t td=0;
      if (!readReg(TouchAddress,0x02,&td,1)) {
        ++info.errors;
        if (++failed>=3) retry(now);
        return false;
      }
      ++info.reads;
      info.ready=true;info.fault=false;
      failed=0;seen=info.edges;phase=Phase::Listen;
      waiting=(td&15)!=0;
      lastEvent=now;
      return false;
    }
    const bool signaled=seen!=info.edges;
    const bool low=digitalRead(TouchInt)==LOW;
    if (signaled) { seen=info.edges; waiting=true;lastEvent=now; }
    if (!waiting && !low && !decoder.pressed()) return false;
    if (now-lastRead<8u) return false;
    lastRead=now;
    bool ok=false;
    const bool pressed=decoder.sample(tap,ok);
    if (!ok) {
      ++info.errors;
      // Epäonnistunut vapautuksen tarkistus lepotilassa ei ole pysyvä vika.
      if (!waiting && !low) {decoder.clear();failed=0;return false;}
      if (++failed>=5) retry(now);
      return false;
    }
    ++info.reads;
    failed=0;
    if (pressed) ++info.taps;
    // Nopea kosketus saattaa tulla ennen ensimmäistä kelvollista koordinaattia.
    waiting=waiting && !decoder.pressed() && now-lastEvent<45u;
    return pressed;
  }
};
class Qmi8658 {
  uint8_t addr=0;
  uint32_t previous=0xFFFFFFFFu;
  static float axis(const uint8_t* p) {
    return static_cast<int16_t>(static_cast<uint16_t>(p[0])|(static_cast<uint16_t>(p[1])<<8));
  }
public:
  uint8_t begin() {
    addr=0;
    for (uint8_t candidate=0x6a; candidate<=0x6b; ++candidate) {
      uint8_t id=0;
      if (!readReg(candidate,0x00,&id,1) || id!=0x05) continue;
      // QMI8658C taulukko 24. Anturit pois asetusten ajaksi, automaattinen osoitteen kasvatus.
      if (!writeReg(candidate,0x08,0x00) || !writeReg(candidate,0x02,0x40) ||
          !writeReg(candidate,0x14,0x00) ||  // FIFO pois
          !writeReg(candidate,0x03,0x16) ||  // ±4 g, 125 Hz
          !writeReg(candidate,0x04,0x56) ||  // ±512 dps, 125 Hz
          !writeReg(candidate,0x06,0x77) ||  // molemmat alipäästöt 14 % ODR:stä
          !writeReg(candidate,0x08,0x03)) continue;
      addr=candidate;
      previous=0xFFFFFFFFu;
      break;
    }
    return addr;
  }
  bool next(vbt::Vector &a,vbt::Vector &w) {
    // Yksi peräkkäinen luku. Laskuri 0x30–32, lämpötila 0x33–34, kuusi akselia 0x35–40.
    uint8_t b[17];
    if (!addr || !readReg(addr,0x30,b,sizeof b)) return false;
    const uint32_t stamp=b[0]|(uint32_t(b[1])<<8)|(uint32_t(b[2])<<16);
    if (stamp==previous) return false;
    previous=stamp;
    a=vbt::Vector{axis(b+5),axis(b+7),axis(b+9)}*(vbt::G/8192.f);
    w=vbt::Vector{axis(b+11),axis(b+13),axis(b+15)}*(0.01745329252f/64.f);
    return true;
  }
};
} // namespace board