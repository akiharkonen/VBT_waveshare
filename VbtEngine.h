#pragma once
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <cstring>

// VBT 1.4. Kuusiakselinen mittaus. Yhteensopiva myös kelloversioiden 1.2 ja 1.3 kanssa.
// Syötteet m/s², rad/s ja monotoninen aika mikrosekunteina.
namespace vbt {
constexpr unsigned Capacity = 100;
constexpr float G = 9.80665f;

enum class Mount : uint8_t { Wrist = 0, BarbellEnd = 1 };
enum class Exercise : uint8_t {
  General = 0,
  BenchPress = 1,
  Squat = 2,
  Deadlift = 3,
  BarbellRow = 4,
  LatPulldown = 5,
  OverheadPress = 6
};

inline const char* mountId(Mount m) {
  switch (m) {
    case Mount::BarbellEnd: return "barbell_end";
    case Mount::Wrist:
    default: return "wrist";
  }
}

inline const char* mountLabel(Mount m) {
  switch (m) {
    case Mount::BarbellEnd: return "Tangon pää";
    case Mount::Wrist:
    default: return "Ranne";
  }
}

inline const char* mountShortLabel(Mount m) {
  switch (m) {
    case Mount::BarbellEnd: return "Tanko";
    case Mount::Wrist:
    default: return "Ranne";
  }
}

inline bool parseMount(const char* s, Mount &out) {
  if (!s) return false;
  if (!strcmp(s, "wrist") || !strcmp(s, "ranne")) { out = Mount::Wrist; return true; }
  if (!strcmp(s, "barbell_end") || !strcmp(s, "tangon_paa") || !strcmp(s, "barbell")) {
    out = Mount::BarbellEnd;
    return true;
  }
  return false;
}

inline const char* exerciseId(Exercise e) {
  switch (e) {
    case Exercise::BenchPress:    return "bench_press";
    case Exercise::Squat:         return "squat";
    case Exercise::Deadlift:      return "deadlift";
    case Exercise::BarbellRow:    return "barbell_row";
    case Exercise::LatPulldown:   return "lat_pulldown";
    case Exercise::OverheadPress: return "overhead_press";
    case Exercise::General:
    default:                      return "general";
  }
}

inline const char* exerciseLabel(Exercise e) {
  switch (e) {
    case Exercise::BenchPress:    return "Penkkipunnerrus";
    case Exercise::Squat:         return "Kyykky";
    case Exercise::Deadlift:      return "Maastaveto";
    case Exercise::BarbellRow:    return "Soutu tangolla";
    case Exercise::LatPulldown:   return "Ylätalja";
    case Exercise::OverheadPress: return "Pystypunnerrus";
    case Exercise::General:
    default:                      return "Yleinen";
  }
}

inline const char* exerciseShortLabel(Exercise e) {
  switch (e) {
    case Exercise::BenchPress:    return "Penkki";
    case Exercise::Squat:         return "Kyykky";
    case Exercise::Deadlift:      return "Mave";
    case Exercise::BarbellRow:    return "Soutu";
    case Exercise::LatPulldown:   return "Ylätalja";
    case Exercise::OverheadPress: return "Pysty";
    case Exercise::General:
    default:                      return "Yleinen";
  }
}

inline bool parseExercise(const char* s, Exercise &out) {
  if (!s) return false;
  if (!strcmp(s, "general"))        { out = Exercise::General; return true; }
  if (!strcmp(s, "bench_press"))    { out = Exercise::BenchPress; return true; }
  if (!strcmp(s, "squat"))          { out = Exercise::Squat; return true; }
  if (!strcmp(s, "deadlift"))       { out = Exercise::Deadlift; return true; }
  if (!strcmp(s, "barbell_row"))    { out = Exercise::BarbellRow; return true; }
  if (!strcmp(s, "lat_pulldown"))   { out = Exercise::LatPulldown; return true; }
  if (!strcmp(s, "overhead_press")) { out = Exercise::OverheadPress; return true; }
  return false;
}

struct Vector {
  float x, y, z;
  Vector operator+(Vector b) const { return {x+b.x, y+b.y, z+b.z}; }
  Vector operator-(Vector b) const { return {x-b.x, y-b.y, z-b.z}; }
  Vector operator*(float f) const { return {x*f, y*f, z*f}; }
  float dot(Vector b) const { return x*b.x+y*b.y+z*b.z; }
  float length() const { return sqrtf(dot(*this)); }
  Vector cross(Vector b) const { return {y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x}; }
};

struct Rep { float mean, peak, travel, duration; };
enum class State { Missing, Idle, Calibrating, Running, Paused, Full };
enum class Action { Start, Pause, Clear, Calibrate };

struct Snapshot {
  State state = State::Missing;
  unsigned revision = 1, count = 0;
  bool calibrated = false;  // Sarjakohtainen, myös ennen ensimmäistä toistoa.
  Mount mount = Mount::Wrist;
  Exercise exercise = Exercise::General;
  Rep reps[Capacity]{};
  Exercise repExercises[Capacity]{};
  bool active() const { return state==State::Running || state==State::Calibrating; }
  bool canStart() const { return state==State::Idle || state==State::Paused; }
};

inline const char* stateName(State s) {
  switch (s) {
    case State::Idle: return "idle";
    case State::Calibrating: return "calibrating";
    case State::Running: return "running";
    case State::Paused: return "paused";
    case State::Full: return "full";
    default: return "missing";
  }
}

struct Stats {
  float last = 0, peak = 0, best = 0, average = 0, loss = 0;
  unsigned fastest = 0;
  explicit Stats(const Snapshot &s) {
    if (!s.count) return;
    last = s.reps[s.count-1].mean;
    peak = s.reps[s.count-1].peak;
    for (unsigned i=0; i<s.count; ++i) {
      average += s.reps[i].mean;
      if (s.reps[i].mean > best) { best = s.reps[i].mean; fastest = i; }
    }
    average /= s.count;
    loss = best > 0 ? 100.0f*(best-last)/best : 0;
  }
};

struct Detection {
  unsigned gaps=0, invalid=0, limits=0, shortTravel=0, shortTime=0, slow=0;
  Rep lastRejected{};
};

class Engine {
  struct Calibration {
    int64_t start = 0;
    unsigned count = 0;
    Vector sumA{}, sumW{};
    float sumA2 = 0, sumW2 = 0;
    State returnState = State::Running;
  } cal;

  // Vain keskeneräisen liikkeen tiedot. Puskuri on osa yhtä staattista Engine-oliota.
  // Aika ms, pystyvauhti mm/s. 125 Hz:n näytteillä tilaa noin 12 sekunnille.
  struct Point { uint16_t ms; int16_t mmps; };
  static constexpr unsigned Slots = 1536;
  Point path[Slots]{};

  struct Motion {
    unsigned used=0;
    float speed=0, smoothed=0, prevAccel=0, quiet=0, time=0, net=0, down=0;
    float valley=0, peak=0, rebound=0;
    bool lifting=false;
  } motion;

  Detection detection;
  Snapshot result;
  Vector up{0,0,1}, bias{};
  float gravity = G;
  int64_t lastUs = 0;

  struct Tuning {
    float calmAcc;
    float calmSmooth;
    float calmInt;
    float calmAng;
    float minTravel;
    float minDuration;
    float minPeak;
    bool allowFloorStart;
    bool liftOnlyReset;
    float calMaxAccRms;
    float calMaxGyroRms;
    float calMaxGyroBias;
  };

  Tuning tuning() const {
    Tuning t{};
    if (result.mount == Mount::BarbellEnd) {
      t.calmAcc = 0.62f;
      t.calmSmooth = 0.20f;
      t.calmInt = 0.45f;
      t.calmAng = 0.42f;
      t.calMaxAccRms = 0.65f;
      t.calMaxGyroRms = 0.22f;
      t.calMaxGyroBias = 0.30f;
    } else {
      // Ranne
      t.calmAcc = 0.48f;
      t.calmSmooth = 0.14f;
      t.calmInt = 0.33f;
      t.calmAng = 0.32f;
      t.calMaxAccRms = 0.55f;
      t.calMaxGyroRms = 0.18f;
      t.calMaxGyroBias = 0.25f;
    }

    t.minTravel = 0.10f;
    t.minDuration = 0.15f;
    t.minPeak = 0.10f;
    t.allowFloorStart = false;
    t.liftOnlyReset = false;

    switch (result.exercise) {
      case Exercise::Deadlift:
        // Maastavedossa mitataan vain nousu alhaalta ylös; lasku tai pudotus
        // nollaa liikeikkunan ja seuraava toisto alkaa jälleen alhaalta.
        t.minTravel = 0.15f;
        t.allowFloorStart = true;
        t.liftOnlyReset = true;
        break;
      case Exercise::Squat:
        t.minTravel = 0.18f;
        break;
      case Exercise::BenchPress:
      case Exercise::OverheadPress:
        t.minTravel = 0.14f;
        break;
      case Exercise::BarbellRow:
      case Exercise::LatPulldown:
        t.minTravel = 0.15f;
        t.allowFloorStart = true;
        break;
      case Exercise::General:
      default:
        break;
    }
    return t;
  }

  void discardMotion() {
    // Näytekatko tai epäuskottava nosto ei muuta sarjan kalibrointia tai toistoja.
    motion = {};
    lastUs = 0;
  }

  void change(State next) {
    result.state = next;
    ++result.revision;
    discardMotion();
    if (next != State::Calibrating) cal = {};
  }

  void beginCalibration(State afterCalib) {
    const State prevReturn = (result.state == State::Calibrating) ? cal.returnState : afterCalib;
    change(State::Calibrating);
    cal = {};
    cal.returnState = prevReturn;
  }

  void resetCalWindow() {
    const State savedReturn = cal.returnState;
    cal = {};
    cal.returnState = savedReturn;
  }

  void calibrate(Vector a, Vector w, int64_t us) {
    if (!cal.count) {
      resetCalWindow();
      cal.start = us;
    }
    cal.sumA = cal.sumA + a;
    cal.sumW = cal.sumW + w;
    cal.sumA2 += a.dot(a);
    cal.sumW2 += w.dot(w);
    ++cal.count;
    if (us - cal.start < 1200000) return;

    const Tuning t = tuning();
    const float f = 1.0f / cal.count;
    const Vector av = cal.sumA * f;
    const Vector bv = cal.sumW * f;
    const float g = av.length();
    const float ar = sqrtf(fmaxf(0.0f, cal.sumA2 * f - av.dot(av)));
    const float wr = sqrtf(fmaxf(0.0f, cal.sumW2 * f - bv.dot(bv)));

    if (cal.count >= 60 && g > 8.2f && g < 11.4f &&
        bv.length() < t.calMaxGyroBias && ar < t.calMaxAccRms && wr < t.calMaxGyroRms) {
      gravity = g;
      up = av * (1.0f / g);
      bias = bv;
      result.calibrated = true;
      const State target = (result.count == Capacity) ? State::Full : cal.returnState;
      change(target);
    } else {
      resetCalWindow(); // Uusi ikkuna, jos anturi liikkui liikaa.
    }
  }

  // Arvioi nousu vasta, kun suunta on vaihtunut tai liike on pysähtynyt.
  // Jakson alussa ja lopussa nopeus on noin nolla. Jaa jäännösvirhe
  // ajalle lineaarisesti. Kalibroinnin gravity, bias ja up eivät muutu tässä.
  void finish(unsigned n, float residual) {
    if (n<2 || !path[n-1].ms) return;
    const Tuning t = tuning();
    const float slope = residual/path[n-1].ms;
    float previous=0, height=0, low=0, start=0, peak=0, maxRise=0, end=0;
    float last=0, movingFrom=-1, movingUntil=0;
    for (unsigned i=0; i<n; ++i) {
      const auto &p=path[i];
      const float tSec=p.ms*.001f;
      const float v=p.mmps*.001f-slope*p.ms;
      height+=0.5f*(previous+v)*(tSec-last);
      if (height<low) {
        low=height; start=tSec; peak=0; maxRise=0; movingFrom=-1; movingUntil=0;
      }
      if (v>.025f && movingFrom<0) movingFrom=last;
      if (previous>.025f) movingUntil=tSec;
      peak=fmaxf(peak,v);
      if (height-low>maxRise) { maxRise=height-low; end=tSec; }
      previous=v;
      last=tSec;
    }
    // Rajaa mahdollinen paikallaanolo nopean nousun molemmista päistä.
    if (peak>.65f && movingUntil>movingFrom && movingFrom>=0) {
      if (movingFrom-start>.090f) start=movingFrom;
      if (end-movingUntil>.090f) end=movingUntil;
    }
    const float duration=end-start;
    if (maxRise<.018f || duration<=0) return; // Lepokohina ja pelkkä lasku
    Rep r={maxRise/duration, peak, maxRise, duration};
    if (duration>8.f || maxRise>1.5f || peak>4.f) { ++detection.limits; return; }
    if (duration<t.minDuration || maxRise<t.minTravel || peak<t.minPeak) {
      if (maxRise<t.minTravel) ++detection.shortTravel;
      else if (duration<t.minDuration) ++detection.shortTime;
      else ++detection.slow;
      detection.lastRejected=r;
      return;
    }
    if (result.count<Capacity) {
      result.repExercises[result.count]=result.exercise;
      result.reps[result.count++]=r;
      ++result.revision;
      if (result.count==Capacity) change(State::Full);
    }
  }

  void integrate(float acc, float intensity, float angular, float dt) {
    auto &m=motion;
    const Tuning t=tuning();
    const float prev=m.speed;
    // Lepoa arvioidaan myös kiihtyvyyden pituudesta, jotta pieni asentovirhe
    // ei estä pysähdyksen tunnistamista ranteen kierron jälkeen.
    m.smoothed+=dt/(.026f+dt)*(intensity-m.smoothed);
    const bool calm=fabsf(acc)<t.calmAcc && fabsf(m.smoothed)<t.calmSmooth &&
                    fabsf(intensity)<t.calmInt && angular<t.calmAng;
    if (!m.used && calm && fabsf(acc)<.13f && fabsf(prev)<.015f) { m={}; return; }
    m.speed+=.5f*(m.prevAccel+acc)*dt;
    m.prevAccel=acc;
    m.time+=dt;
    if (!std::isfinite(m.speed) || fabsf(m.speed)>4.f || m.used>=Slots || m.time>12.f) {
      ++detection.limits; m={}; return;
    }
    m.net+=.5f*(prev+m.speed)*dt;
    m.down+=.5f*(fmaxf(0,-prev)+fmaxf(0,-m.speed))*dt;
    if (!t.allowFloorStart && m.down<.012f && (m.time>8.f || m.net>1.50f)) {
      ++detection.limits; m={}; return;
    }
    if (m.speed<m.valley) {
      m.valley=m.speed;
      if (!m.lifting) m.peak=m.speed;
    }
    m.peak=fmaxf(m.peak,m.speed);
    m.rebound=fmaxf(m.rebound,m.speed-m.valley);
    if (m.speed>.035f) m.lifting=true;
    path[m.used++]={static_cast<uint16_t>(m.time*1000.f+.5f),
                    static_cast<int16_t>(lroundf(m.speed*1000.f))};

    // Maastavedossa nousuvaiheen päätyttyä tai painon laskiessa/pudotessa
    // nollataan liikeikkuna heti, jotta lasku tai pudotus ei sekoitu toistoon
    // ja seuraava toisto alkaa puhtaasti alhaalta ylös.
    if (t.liftOnlyReset && m.lifting && (m.speed<-.06f || acc<-1.8f)) {
      finish(m.used, m.speed);
      m={};
      return;
    }

    const float brake=m.peak-m.speed;
    // Lähes tasainen kiihtyvyys voi tarkoittaa myös tasaista liikenopeutta.
    // Edellytä jarrutusta, suunnanvaihtoa tai aivan pientä liikettä.
    const bool slowed=brake>.045f && m.speed<.60f*m.peak+.012f;
    const bool bottom=m.valley<-.06f && m.speed<.085f && m.rebound>.045f;
    const bool small=m.peak<.085f && m.valley>-.085f;
    const bool floorLift=t.allowFloorStart && m.lifting && m.peak>.18f && m.speed<.05f;
    m.quiet=(calm && (slowed || bottom || small || floorLift)) ? m.quiet+dt : 0;
    if (m.quiet>=.14f) {
      // Käsi pysähtyi. Nopeusvirhe ei saa estää lepokohdan löytymistä.
      unsigned n=m.used;
      while (n>1 && path[n-1].ms*.001f>m.time-m.quiet-.016f) --n;
      finish(n,path[n-1].mmps*.001f);
      m={};
      return;
    }
    if (t.liftOnlyReset) return;

    // Peräkkäisissä toistoissa ei aina ole pysähdystä ylhäällä. Jos liikettä
    // edelsi lasku, arvioi ajautumaa olettaen paluu lähelle lähtökorkeutta.
    const bool cycle=m.valley<-.05f && m.down>.012f && m.rebound>.065f;
    const float bound=.15f*m.time+.02f;
    // Vakiovirhe b kiihtyvyydessä tuottaa poikkeamat b*t²/2 ja b*t.
    const float drift=cycle?fminf(bound,fmaxf(-bound,2.f*m.net/m.time)):0.f;
    if (brake>.045f && (m.peak>.065f || cycle) && m.speed<=drift && acc<-.10f) {
      const float next=m.speed-drift;
      finish(m.used,drift);
      m={};
      // Viimeinen näyte voi jo kuulua seuraavan toiston laskuvaiheeseen.
      m.speed=fmaxf(next,-fabsf(acc*dt));
      m.prevAccel=acc;
    }
  }

public:
  const Detection& diagnostics() const { return detection; }
  const Snapshot& snapshot() const { return result; }

  void setMount(Mount m) {
    if (result.mount == m) return;
    result.mount = m;
    ++result.revision;
    discardMotion();
  }

  void setExercise(Exercise e) {
    if (result.exercise == e) return;
    result.exercise = e;
    ++result.revision;
    discardMotion();
  }

  void setSensor(bool ok) {
    if (!ok && result.state!=State::Missing) {
      if (result.state==State::Running) ++detection.gaps;
      change(State::Missing);
    }
    if (ok && result.state==State::Missing)
      change(result.count==Capacity ? State::Full : (result.calibrated ? State::Paused : State::Idle));
  }

  // Käyttöliittymän vanha komento ei saa tyhjentää juuri valmistunutta uutta toistoa.
  bool command(Action a, unsigned expected) {
    if (expected!=result.revision) return false;
    if (a==Action::Clear) {
      result.count = 0;
      detection = {};
      result.calibrated = false;
      up = {0,0,1};
      bias = {};
      gravity = G;
      change(result.state==State::Missing ? State::Missing : State::Idle);
    } else if (a==Action::Calibrate) {
      if (result.state==State::Missing) return false;
      const State keepAfter = (result.state==State::Paused) ? State::Paused : State::Idle;
      beginCalibration(keepAfter);
    } else if (a==Action::Start && result.canStart()) {
      // Vain uuden sarjan Aloita voi siirtyä alkukalibrointiin, jos sarjaa ei ole vielä kalibroitu.
      if (result.calibrated) change(State::Running);
      else beginCalibration(State::Running);
    } else if (a==Action::Pause && result.active()) {
      change(result.calibrated ? State::Paused : State::Idle);
    } else return false;
    return true;
  }

  void sample(Vector a, Vector w, int64_t us) {
    if (result.state==State::Missing) setSensor(true);
    if (!result.active() && result.state!=State::Paused) return;
    if (!std::isfinite(a.dot(a)) || !std::isfinite(w.dot(w))) {
      if (result.state==State::Running) ++detection.invalid;
      discardMotion();
      if (result.state==State::Calibrating) resetCalWindow();
      return;
    }
    if (lastUs && (us<=lastUs || us-lastUs>50000)) {
      if (result.state==State::Running) ++detection.gaps;
      discardMotion();
      // Keskeneräiseen kalibrointiin tarvitaan yhtenäinen näyteikkuna.
      if (result.state==State::Calibrating) resetCalWindow();
    }
    const int64_t prev = lastUs;
    lastUs = us;
    if (result.state==State::Calibrating) { calibrate(a,w,us); return; }
    if (!prev) return;
    const float dt = (us-prev)*1.e-6f;
    const Vector omega = w-bias;
    // Maailman pystysuunta anturin koordinaateissa. Kiertoa päivitetään gyrolla.
    const Vector predicted = up + up.cross(omega)*dt;
    const float magnitude=predicted.length();
    if (!std::isfinite(magnitude) || magnitude<0.0001f) {
      if (result.state==State::Running) ++detection.invalid;
      discardMotion(); return;
    }
    up = predicted*(1/magnitude);
    const float length=a.length();
    const float intensity=length-gravity;
    const float angular = omega.length();
    if (!motion.lifting && fabsf(intensity)<0.24f && angular < 0.12f && fabsf(motion.speed)<0.06f) {
      const Vector corrected = up + (a*(1/length)-up)*(dt*0.5f);
      up = corrected*(1/corrected.length());
    }
    // Seurataan kellon asentoa myös tauolla. Kalibrointiarvot pysyvät samoina.
    if (result.state==State::Running) integrate(a.dot(up)-gravity,intensity,angular,dt);
  }
};
} // namespace vbt
