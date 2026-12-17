#pragma once
#include <Arduino_GFX_Library.h>
#include <type_traits>
#include "HttpPanel.h"
#include "WatchUI.h"

namespace device {
static_assert(watch::W==board::Width && watch::H==board::Height,"LCD dimensions");
static Arduino_ESP32QSPI bus(board::PanelCS,board::PanelClock,board::Data0,board::Data1,board::Data2,board::Data3);
// Arduino_GFX:n joissakin versioissa on erillinen IPS-argumentti.
template<typename Driver>
Driver* displayDriver() {
  if constexpr (std::is_constructible<Driver,Arduino_DataBus*,int,int,bool,int,int,int,int,int,int>::value)
    return new Driver(&bus,board::PanelReset,0,false,410,502,22,0,0,0);
  else
    return new Driver(&bus,board::PanelReset,0,410,502,22,0,0,0);
}
static Arduino_CO5300* lcd=nullptr;
static watch::Screen screen;
static vbt::Snapshot snapshot;
static bool network=false,details=false,dirtypixels=true,dimmed=false,usable=false;
static bool lastTouch=false;
static unsigned clients=0,leaseCount=0,tcpCount=0,pageCount=0,httpError=0;
static uint32_t lastClients=0;
static uint32_t lastInput=0,confirmSince=0,lastPaint=0;
static unsigned confirmRevision=0;
static bool confirming=false;

inline vbt::Mount nextMount(vbt::Mount m) {
  return (m == vbt::Mount::Wrist) ? vbt::Mount::BarbellEnd : vbt::Mount::Wrist;
}

inline vbt::Exercise nextExercise(vbt::Exercise e) {
  const unsigned idx = (static_cast<unsigned>(e) + 1u) % 7u;
  return static_cast<vbt::Exercise>(idx);
}

inline void wake() {
  lastInput=millis();
  if (dimmed && lcd) lcd->setBrightness(150);
  dimmed=false;
}
inline void switchPage() {
  confirming=false;
  if (details) details=false; else network=!network;
  dirtypixels=true;
  wake();
}
inline void tap(int x,int y) {
  const bool asleep=dimmed;
  wake();
  if (asleep) return;
  using watch::Hit;
  if (details) {
    if (x>=20 && x<=390 && y>=395 && y<=480) switchPage();
    return;
  }
  const auto k=watch::hit(x,y,network);
  if (k==Hit::Details && snapshot.count) {
    details=true;confirming=false;dirtypixels=true;
    return;
  }
  if (k==Hit::None) return;
  dirtypixels=true;
  if (k==Hit::Wifi || (network && k==Hit::Primary)) { switchPage();return; }
  if (network && k==Hit::Secondary) {
    if (panel::server) panel::stop(); else panel::start();
    return;
  }
  if (confirming) {
    if (k==Hit::Secondary && millis()-confirmSince<5000u)
      session::command(vbt::Action::Clear,confirmRevision);
    confirming=false;
  } else if (k==Hit::Mount) {
    session::configure(nextMount(snapshot.mount),snapshot.exercise,snapshot.revision);
  } else if (k==Hit::Exercise) {
    session::configure(snapshot.mount,nextExercise(snapshot.exercise),snapshot.revision);
  } else if (k==Hit::Primary) {
    session::command(snapshot.active()?vbt::Action::Pause:vbt::Action::Start,snapshot.revision);
  } else if (k==Hit::Calibrate) {
    session::command(vbt::Action::Calibrate,snapshot.revision);
  } else if (k==Hit::Secondary && snapshot.calibrated) {
    confirmRevision=snapshot.revision;
    confirmSince=millis();
    confirming=true;
  }
}
inline void handleBoot() {
  static bool raw=false,stable=false;
  static uint32_t changed=0,pressedAt=0;
  static bool handled=false;
  bool now=digitalRead(board::Boot)==LOW;
  if (now!=raw) {raw=now;changed=millis();}
  if (now!=stable && millis()-changed>35u) {
    stable=now;
    if (stable) { pressedAt=millis();handled=false;wake(); }
    else if (!handled) switchPage();
  }
  if (stable && !handled && network && millis()-pressedAt>=2000u) {
    handled=true;
    if (panel::server) panel::stop(); else panel::start();
    dirtypixels=true;
    wake();
  }
}
inline void serialInput() {
  static char cmd[16];
  static unsigned pos=0;
  while (Serial.available()>0) {
    int c=Serial.read();
    if (c=='\r' || c=='\n') {
      cmd[pos]=0;
      if (!strcmp(cmd,"wifi")) {
        if (!panel::server) panel::start();
        if (panel::server) Serial.printf("%s (avoin) http://%s/\n",panel::ssid,panel::ip);
        dirtypixels=true;
      }
      if (!strcmp(cmd,"diag")) {
        char buf[768]; session::describe(buf,sizeof(buf)); Serial.println(buf);
        if (panel::server) { panel::describeNetwork(buf,sizeof(buf)); Serial.println(buf); }
        else Serial.println("VBT HTTP ei kaynnissa");
      }
      if (!strcmp(cmd,"touch")) session::requestTouchReset.store(true);
      pos=0;
    } else if (c>0 && pos+1<sizeof(cmd)) cmd[pos++]=char(c);
  }
}
inline void begin() {
  Serial.begin(115200);
  pinMode(board::Boot,INPUT_PULLUP);
  delay(150);
  Serial.println("VBT 1.4 / Waveshare ESP32-S3-Touch-AMOLED-2.06");
  lcd=displayDriver<Arduino_CO5300>();
  if (!lcd || !lcd->begin()) {
    lcd=nullptr;
    Serial.println("CO5300:n alustus epaonnistui. Kayta komentoa wifi.");
  } else {
    lcd->setBrightness(150);
    lcd->fillScreen(0);
  }
  usable=session::begin();
  if (!usable) { Serial.println("VBT-tehtava ei kaynnistynyt, tarkista vapaa muisti ja levyvalinta.");return; }
  panel::start();
  lastInput=millis();
  snapshot.revision=0;
}
inline void update() {
  if (!usable) { delay(500);return; }
  handleBoot();
  serialInput();
  board::Tap p{};
  while (xQueueReceive(session::taps,&p,0)==pdTRUE) tap(p.x,p.y);
  const uint32_t now=millis();
  if (network && now-lastInput>=45000u) { network=false;dirtypixels=true; }
  if (confirming && (now-confirmSince>=5000u || session::revision()!=confirmRevision)) {
    confirming=false;dirtypixels=true;
  }
  if (snapshot.revision!=session::revision()) {
    session::read(snapshot);
    if (!snapshot.count) details=false;
    if (!network) { dirtypixels=true; wake(); }
  }
  if (network && panel::server && (now-lastClients>=1000u || dirtypixels)) {
    const unsigned live=WiFi.softAPgetStationNum();
    const unsigned assigned=panel::leases.load(), tcp=panel::sockets.load();
    const unsigned pages=panel::pages.load(), error=panel::lastError.load();
    if (live!=clients || assigned!=leaseCount || tcp!=tcpCount || pages!=pageCount || error!=httpError) {
      clients=live; leaseCount=assigned; tcpCount=tcp; pageCount=pages; httpError=error;
      dirtypixels=true;
    }
    lastClients=now;
  }
  const bool touch=session::touchAvailable.load();
  if (lastTouch!=touch) { lastTouch=touch;dirtypixels=true; }
  if (lcd && dirtypixels && now-lastPaint>=70u) {
    const watch::View ui{network,panel::server!=nullptr,panel::failed,confirming,touch,
                         panel::ssid,clients,panel::ip,details,leaseCount,tcpCount,pageCount,httpError};
    screen.render(snapshot,ui,*lcd);
    lastPaint=millis();
    dirtypixels=false;
  }
  if (!dimmed && millis()-lastInput>=60000u) {
    if (lcd) lcd->setBrightness(25);
    dimmed=true;
  }
  delay(8);
}
} // namespace device
