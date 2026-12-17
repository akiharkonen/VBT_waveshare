#pragma once
#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_random.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include "Session.h"
#include "Dashboard.h"

namespace panel {
static httpd_handle_t server=nullptr;
static const char ssid[]="VBT-Tracker";
static char ip[16]={};
static unsigned nonce=0;
static bool failed=false;
// Tilastot edellisestä Wi-Fi-käynnistyksestä. Tapahtumat tulevat eri tehtävistä.
static std::atomic<unsigned> leases{0}, sockets{0}, pages{0}, lastError{0};
inline void assigned(WiFiEvent_t) {
  ++leases;
  Serial.println("VBT DHCP: IP annettu");
}
inline esp_err_t accepted(httpd_handle_t,int) {
  ++sockets;
  return ESP_OK;
}
inline esp_err_t sendPage(httpd_req_t* req,const char* data,size_t n) {
  const esp_err_t rc=httpd_resp_send(req,data,n);
  if (rc==ESP_OK) ++pages;
  lastError.store(rc==ESP_OK?0u:1u);
  Serial.printf("VBT HTTP GET %s, %u B, tulos %d\n",req->uri,static_cast<unsigned>(n),int(rc));
  return rc;
}
inline esp_err_t headerLimit(httpd_req_t* req,httpd_err_code_t err) {
  lastError.store(431);
  Serial.println("VBT HTTP 431: liian pitkat otsakkeet");
  httpd_resp_send_err(req,err,"HTTP 431. Kokeile yksityista valilehtea.");
  return ESP_FAIL; // Sulje yhteys, koska pyyntö jäi kesken.
}
// ESP-IDF 5.5 sallii otsakerajan kasvattamisen. Vanha versio käyttää omaa rajaansa.
template<typename Config>
inline auto allowHeaders(Config &cfg,int) -> decltype((void)cfg.max_req_hdr_len) {
  if (cfg.max_req_hdr_len<4096) cfg.max_req_hdr_len=4096;
}
template<typename Config> inline void allowHeaders(Config &,long) {}
inline void describeNetwork(char* out,size_t len) {
  snprintf(out,len,"Wi-Fi-laitteita %u\nDHCP IP %u\nTCP 80 %u\nHTTP sivut %u\nHTTP virhe %u\n",
           static_cast<unsigned>(WiFi.softAPgetStationNum()),leases.load(),sockets.load(),
           pages.load(),lastError.load());
}

inline esp_err_t home(httpd_req_t* req) {
  httpd_resp_set_type(req,"text/html; charset=utf-8");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
  return sendPage(req,webui::page,sizeof(webui::page)-1);
}
// Luettava myös Safarilla ilman JavaScriptiä. Sisältää sarjakohtaiset vianrajaustiedot.
inline esp_err_t diagnostics(httpd_req_t* req) {
  char body[640];
  session::describe(body,sizeof(body));
  char network[160],reply[960];
  describeNetwork(network,sizeof(network));
  snprintf(reply,sizeof(reply),
           "VBT 1.4  HTTP OK\nSSID %s (avoin)\nIP %s\n%s%s",ssid,ip,network,body);
  httpd_resp_set_type(req,"text/plain; charset=utf-8");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  return sendPage(req,reply,strlen(reply));
}
inline void makeTag(char* buf,size_t size,unsigned revision) {
  snprintf(buf,size,"%08x-%u",nonce,revision);
}
// Yksi HTTP-palvelintehtävä. Puskuri on erillään tehtävän pinosta.
inline esp_err_t statusResponse(httpd_req_t* req, bool conflict) {
  vbt::Snapshot s;
  session::read(s);
  static char body[5600];
  char tag[32]; makeTag(tag,sizeof(tag),s.revision);
  int pos=snprintf(body,sizeof(body),"{\"tag\":\"%s\",\"status\":\"%s\",\"calibrated\":%s,\"reps\":[",
                   tag,vbt::stateName(s.state),s.calibrated?"true":"false");
  for (unsigned i=0;i<s.count;++i) {
    const auto &r=s.reps[i];
    int written=snprintf(body+pos,sizeof(body)-pos,"%s[%.4f,%.4f,%.4f,%.4f]",i?",":"",r.mean,r.peak,r.travel,r.duration);
    if (written<0 || static_cast<size_t>(pos+written+3)>=sizeof(body))
      return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"JSON");
    pos+=written;
  }
  body[pos++]=']'; body[pos++]='}';
  if (conflict) httpd_resp_set_status(req,"409 Conflict");
  httpd_resp_set_type(req,"application/json");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  return httpd_resp_send(req,body,pos);
}
inline esp_err_t status(httpd_req_t* req) { return statusResponse(req,false); }
inline esp_err_t control(httpd_req_t* req) {
  char supplied[32]{}, expected[32]{};
  const unsigned rev=session::revision();
  makeTag(expected,sizeof(expected),rev);
  if (req->content_len!=0 ||
      httpd_req_get_hdr_value_str(req,"X-VBT-State",supplied,sizeof(supplied))!=ESP_OK ||
      strcmp(supplied,expected)!=0) return statusResponse(req,true);
  vbt::Action action;
  if (!strcmp(req->uri,"/api/start")) action=vbt::Action::Start;
  else if (!strcmp(req->uri,"/api/pause")) action=vbt::Action::Pause;
  else if (!strcmp(req->uri,"/api/clear")) action=vbt::Action::Clear;
  else return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Komento");
  return statusResponse(req,!session::command(action,rev));
}
inline bool route(const char* path,httpd_method_t method,esp_err_t (*fn)(httpd_req_t*)) {
  httpd_uri_t u{};
  u.uri=path; u.method=method; u.handler=fn;
  return httpd_register_uri_handler(server,&u)==ESP_OK;
}
inline void stop() {
  if (server) { httpd_stop(server); server=nullptr; }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  failed=false;
}
inline bool start() {
  if (server) return true;
  static bool watching=false;
  if (!watching) {
    WiFi.onEvent(assigned,ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED);
    watching=true;
  }
  leases.store(0); sockets.store(0); pages.store(0); lastError.store(0);
  bool ok=WiFi.mode(WIFI_AP);
  if (ok) {
    nonce=esp_random();
    const IPAddress local(192,168,4,1);
    // Avoin, näkyvä tukiasema. Ei reititystä internetiin.
    ok=WiFi.softAP(ssid,nullptr,1,0,4);
    // Oletusosoite on jo oikea tavallisessa kokoonpanossa. Jätä DHCP silloin rauhaan.
    if (ok && !(WiFi.softAPIP()==local))
      ok=WiFi.softAPConfig(local,local,IPAddress(255,255,255,0)) && WiFi.softAPIP()==local;
  }
  if (ok) {
    snprintf(ip,sizeof(ip),"%s",WiFi.softAPIP().toString().c_str());
    httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();
    cfg.server_port=80;
    cfg.open_fn=accepted;
    allowHeaders(cfg,0);
    cfg.max_uri_handlers=8;
    cfg.stack_size=9216;
    cfg.lru_purge_enable=true;
    cfg.recv_wait_timeout=3;
    cfg.send_wait_timeout=3;
    ok=httpd_start(&server,&cfg)==ESP_OK;
  }
  if (ok) {
    if (httpd_register_err_handler(server,HTTPD_431_REQ_HDR_FIELDS_TOO_LARGE,headerLimit)!=ESP_OK)
      Serial.println("VBT: HTTP 431 -seuranta ei kaynnistynyt");
  }
  if (ok) ok=route("/",HTTP_GET,home) && route("/index.html",HTTP_GET,home) &&
             route("/diag",HTTP_GET,diagnostics) && route("/api/status",HTTP_GET,status) &&
             route("/api/start",HTTP_POST,control) && route("/api/pause",HTTP_POST,control) &&
             route("/api/clear",HTTP_POST,control);
  if (!ok) {
    stop(); failed=true;
    Serial.println("Wi-Fi tai HTTP-palvelin ei kaynnistynyt. Yrita uudelleen Wi-Fi-sivulta.");
  } else {
    failed=false;
    Serial.printf("VBT 1.4 | Avoin verkko %s  http://%s/  | Sarjakomennot wifi, diag ja touch\n",ssid,ip);
  }
  return ok;
}
} // namespace panel
