#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <atomic>
#include "BoardIO.h"

namespace session {
static vbt::Engine engine;
static SemaphoreHandle_t mutex=nullptr;
static QueueHandle_t taps=nullptr;
static std::atomic<bool> touchAvailable{true},requestTouchReset{false};
static std::atomic<unsigned> imuHz{0};
static board::TouchReport latest;
static bool busReady=false;

// Lukko kattaa vain tilatiedot. Verkkoliikenne, I2C ja näytön piirto tapahtuvat lukon ulkopuolella.
struct Guard {
  Guard() { xSemaphoreTake(mutex,portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(mutex); }
  Guard(const Guard&)=delete;
  Guard& operator=(const Guard&)=delete;
};
inline void read(vbt::Snapshot &out) { Guard g; out=engine.snapshot(); }
inline unsigned revision() { Guard g; return engine.snapshot().revision; }
inline bool command(vbt::Action action,unsigned rev) { Guard g; return engine.command(action,rev); }
inline bool configure(vbt::Mount mount,vbt::Exercise exercise,unsigned rev) {
  Guard g;
  if (engine.snapshot().revision!=rev) return false;
  engine.setMount(mount);
  engine.setExercise(exercise);
  return true;
}
inline void describe(char* buf,size_t size) {
  board::TouchReport data;
  vbt::Detection d;
  vbt::Snapshot snap;
  bool bus;
  { Guard g;data=latest;bus=busReady;d=engine.diagnostics();snap=engine.snapshot(); }
  snprintf(buf,size,
    "Kiinnitys %s (%s)\nLiike %s (%s)\n"
    "I2C SDA15 SCL14 %u kHz  %s\nQMI8658 %u Hz\nFT3168 0x38  %s\n"
    "GPIO38 IRQ %u\nFT reads %u\nFT errors %u\nFT taps %u\nFT resets %u\n"
    "\nSarja\nToistot %u\nNäytekatkot %u\nVirhenäytteet %u\nYlärajan ylitykset %u\n"
    "Alle 10 cm %u\nAlle 0,15 s %u\nHuippu alle 0,10 m/s %u\n",
    vbt::mountLabel(snap.mount),vbt::mountId(snap.mount),
    vbt::exerciseLabel(snap.exercise),vbt::exerciseId(snap.exercise),
    data.khz,bus?"OK":"ei valmis",imuHz.load(),
    data.ready?"OK":data.fault?"ei vastausta":"alustetaan",
    data.edges,data.reads,data.errors,data.taps,data.resets,
    snap.count,d.gaps,d.invalid,d.limits,d.shortTravel,d.shortTime,d.slow);
  if (d.lastRejected.duration>0 && size) {
    const size_t n=strlen(buf);
    snprintf(buf+n,size-n,"Viimeisin alitus %.1f cm, %.3f s, huippu %.3f m/s\n",
             100*d.lastRejected.travel,d.lastRejected.duration,d.lastRejected.peak);
  }
}
inline void sensorTask(void*) {
  // Kaikki I2C-tapahtumat kulkevat saman tehtävän kautta.
  board::Qmi8658 imu;
  board::TouchService touch;
  bool bus=false,found=false;
  unsigned frames=0;
  uint32_t lastTry=millis()-2500u,lastDiag=millis()-500u,lastData=0,lastLog=millis();
  for (;;) {
    uint32_t now=millis();
    if (!found && now-lastTry>=2000u) {
      lastTry=now;
      if (!bus) {
        bus=Wire.begin(board::Sda,board::Scl,400000);
        if (bus) {
          Wire.setTimeOut(15);
          touch.begin();
          { Guard g;busReady=true; }
        } else Serial.println("I2C ei kaynnistynyt");
      }
      if (bus) {
        uint8_t address=imu.begin();
        found=address!=0;
        if (found) {
          Serial.printf("QMI8658 0x%02X OK, 125 Hz\n",address);
          lastData=millis();
        } else Serial.println("QMI8658 ei vastaa osoitteessa 0x6A tai 0x6B");
      }
    }
    now=millis();
    if (bus) {
      if (requestTouchReset.exchange(false)) touch.restart();
      board::Tap point{};
      if (touch.poll(point)) xQueueSend(taps,&point,0);
      const auto &r=touch.report();
      touchAvailable.store(!r.fault);
      if (now-lastDiag>=200u) {
        lastDiag=now; Guard g; latest=r;
      }
    } else touchAvailable.store(false);
    if (found) {
      vbt::Vector a{}, w{};
      if (imu.next(a,w)) {
        const int64_t stamp=esp_timer_get_time();
        lastData=millis(); ++frames;
        Guard g;
        engine.sample(a,w,stamp);
      } else if (millis()-lastData>600u) {
        found=false;
        { Guard g; engine.setSensor(false); }
        Serial.println("QMI8658 naytteet keskeytyivat, yritetaan uudelleen");
      }
    }
    if (now-lastLog>=5000u) {
      const unsigned hz=frames*1000u/(now-lastLog);
      lastLog=now; frames=0; imuHz.store(hz);
      const char* state; unsigned reps;
      { Guard g; state=vbt::stateName(engine.snapshot().state); reps=engine.snapshot().count; }
      const auto &r=touch.report();
      Serial.printf("VBT %s, toistot %u, IMU %u Hz, FT3168 %s, IRQ %u, taps %u, err %u, %u kHz\n",
                    state,reps,hz,r.ready?"OK":r.fault?"virhe":"alustus",r.edges,r.taps,r.errors,r.khz);
    }
    vTaskDelay(pdMS_TO_TICKS(2) ? pdMS_TO_TICKS(2) : 1);
  }
}
inline bool begin() {
  mutex=xSemaphoreCreateMutex();
  taps=xQueueCreate(5,sizeof(board::Tap));
  return mutex && taps && xTaskCreatePinnedToCore(sensorTask,"VBT-IMU",5120,nullptr,3,nullptr,1)==pdPASS;
}
} // namespace session