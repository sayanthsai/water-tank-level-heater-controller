/*
 * AQUA PURIFIER PRO - ESP32 (v4 - ASCII SAFE)
 * Libs: ESPAsyncWebServer, AsyncTCP, ArduinoJson, MAX6675
 * Top US:  TRIG=18 ECHO=21
 * Bot US:  TRIG=22 ECHO=17
 * Thermo:  CS=23 SO=19 SCK=5
 * Heater=13  Solenoid=14  Pump=27
 * AP: "AquaPurifier" / "CHANGE_ME_1234"  ->  http://192.168.4.1
 */

#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <max6675.h>

const char* AP_SSID = "AquaPurifier";
const char* AP_PASS = "CHANGE_ME_1234";

#define TOP_TRIG  18
#define TOP_ECHO  21
#define BOT_TRIG  22
#define BOT_ECHO  17
#define THERMO_CS   23
#define THERMO_SO   19
#define THERMO_SCK   5
#define HEATER_RELAY   13
#define SOLENOID_RELAY 14
#define PUMP_RELAY     27
#define RELAY_ON  LOW
#define RELAY_OFF HIGH

#define TEMP_LOW  45.0f
#define TEMP_HIGH 100.0f

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
Preferences    prefs;
MAX6675        tc(THERMO_SCK, THERMO_CS, THERMO_SO);

float topMin=20, topMax=5, botMin=15, botMax=3;
bool  calibrated=false;
bool  heaterOn=false, pumpOn=false, solOn=false;

volatile float topDist=-1, botDist=-1, tempC=0;
volatile bool  busy=false;
unsigned long  lastTx=0;

// ---------------------------------------------------------------
//  HTML - 100% ASCII only. No emoji, no Unicode symbols.
//  All special chars use HTML entities (&middot; &oplus; etc.)
// ---------------------------------------------------------------
const char HTML[] PROGMEM =
"<!DOCTYPE html>"
"<html>"
"<head>"
"<meta charset=\"UTF-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
"<title>AquaPurifier</title>"
"<style>"
"*{box-sizing:border-box;margin:0;padding:0}"
"body{background:#07111f;color:#aecde0;font-family:monospace;font-size:13px;padding:12px}"
"h1{font-size:14px;letter-spacing:3px;color:#00d4ff;margin-bottom:2px}"
"p.sub{font-size:9px;color:#2d5070;letter-spacing:2px;margin-bottom:14px}"
".row{display:flex;gap:10px;margin-bottom:10px;flex-wrap:wrap}"
".card{flex:1;min-width:140px;background:#0b1929;border:1px solid #0d3555;border-radius:10px;padding:12px}"
".lbl{font-size:8px;letter-spacing:2.5px;color:#2d5070;margin-bottom:8px;text-transform:uppercase}"
".tank{height:90px;background:#040d18;border:1px solid #0d3555;border-radius:6px;position:relative;overflow:hidden;margin-bottom:8px}"
".fill{position:absolute;bottom:0;left:0;right:0;background:linear-gradient(#1a6bd4,#0a3fa8);transition:height 1s ease;border-radius:0 0 5px 5px}"
".tank-pct{font-size:22px;font-weight:bold;color:#00d4ff;text-align:center}"
".tank-cm{font-size:10px;color:#2d5070;text-align:center;margin-top:2px}"
".temp-val{font-size:36px;font-weight:bold;color:#00d4ff;text-align:center;line-height:1}"
".temp-bar{height:8px;background:#040d18;border:1px solid #0d3555;border-radius:4px;margin:8px 0 4px;overflow:hidden}"
".temp-fill{height:100%;background:linear-gradient(90deg,#0055ff,#00d4ff);transition:width 1s ease;border-radius:4px}"
".temp-lim{display:flex;justify-content:space-between;font-size:9px;color:#2d5070}"
".relay{display:flex;justify-content:space-between;align-items:center;padding:7px 10px;border-radius:7px;"
  "background:#040d18;border:1px solid #0a2035;margin-bottom:6px;transition:all .3s}"
".relay.on{border-color:#00ff88;background:#041a0e}"
".rname{font-size:9px;letter-spacing:1.5px;color:#2d5070}"
".relay.on .rname{color:#00ff88}"
".rbadge{font-size:9px;color:#2d5070;display:flex;align-items:center;gap:5px}"
".relay.on .rbadge{color:#00ff88}"
".dot{width:6px;height:6px;border-radius:50%;background:currentColor}"
".relay.on .dot{box-shadow:0 0 5px #00ff88}"
".sbar{display:flex;justify-content:space-between;align-items:center;margin-bottom:12px;"
  "padding-bottom:10px;border-bottom:1px solid #0d3555}"
".pill{font-size:9px;letter-spacing:1px;display:flex;align-items:center;gap:5px}"
".pd{width:7px;height:7px;border-radius:50%;background:#00ff88}"
".pd.off{background:#ff8c00}"
".warn{display:none;background:#1a0e00;border:1px solid #ff8c00;border-radius:7px;"
  "padding:9px 12px;font-size:10px;color:#ff8c00;margin-bottom:10px}"
".warn.show{display:block}"
".btn{width:100%;padding:12px;background:transparent;border:1px solid #00d4ff;border-radius:8px;"
  "color:#00d4ff;font-family:monospace;font-size:10px;letter-spacing:3px;cursor:pointer;"
  "margin-top:4px;transition:all .25s}"
".btn:hover{background:rgba(0,212,255,.07)}"
".ov{display:none;position:fixed;inset:0;background:rgba(4,9,22,.97);z-index:100;"
  "padding:16px;align-items:center;justify-content:center}"
".ov.show{display:flex}"
".box{background:#0b1929;border:1px solid #0d3555;border-radius:12px;padding:22px;"
  "width:100%;max-width:380px}"
".box h2{font-size:11px;letter-spacing:3px;color:#00d4ff;text-align:center;margin-bottom:16px}"
".steps{display:flex;gap:6px;justify-content:center;margin-bottom:18px}"
".st{width:32px;height:4px;border-radius:2px;background:#0d3555;transition:.3s}"
".st.cur{background:#00d4ff}"
".st.done{background:#00ff88}"
".ws{display:none}"
".ws.show{display:block}"
".wtank{font-size:15px;font-weight:bold;color:#fff;text-align:center;margin-bottom:2px}"
".wsub{font-size:9px;color:#2d5070;letter-spacing:1.5px;text-align:center;margin-bottom:14px}"
".instr{background:#040d18;border:1px solid #0d3555;border-radius:8px;padding:12px;"
  "text-align:center;margin-bottom:12px;font-size:12px;line-height:1.6;color:#aecde0}"
".ico{font-size:24px;display:block;margin-bottom:6px}"
".live{text-align:center;margin-bottom:14px}"
".live-lbl{font-size:8px;letter-spacing:2px;color:#2d5070;margin-bottom:4px}"
".live-num{font-size:40px;font-weight:bold;color:#00d4ff;line-height:1}"
".live-u{font-size:13px;color:#2d5070}"
".btncap{width:100%;padding:13px;border:none;border-radius:8px;background:#0055ff;"
  "color:#fff;font-family:monospace;font-size:11px;letter-spacing:2px;cursor:pointer;transition:all .25s}"
".btncap:hover{background:#0066ff}"
".btncap:disabled{opacity:.4;cursor:not-allowed}"
".sumrow{display:flex;justify-content:space-between;padding:5px 0;font-size:11px;"
  "border-bottom:1px solid #0d3555}"
".sumrow:last-child{border-bottom:none}"
".sk{color:#2d5070}"
".sv{color:#00ff88;font-weight:bold}"
".btndone{width:100%;padding:12px;background:transparent;border:1px solid #00ff88;"
  "border-radius:8px;color:#00ff88;font-family:monospace;font-size:10px;"
  "letter-spacing:2px;cursor:pointer;transition:.25s}"
".btndone:hover{background:rgba(0,255,136,.07)}"
"@media(max-width:420px){.row{flex-direction:column}}"
"</style>"
"</head>"
"<body>"

"<div class=\"sbar\">"
  "<h1>[~] AQUA PURIFIER</h1>"
  "<div class=\"pill\"><div class=\"pd\" id=\"pd\"></div><span id=\"cs\">LIVE</span></div>"
"</div>"
"<p class=\"sub\">SMART WATER MANAGEMENT &middot; ESP32</p>"

"<div class=\"warn\" id=\"warnbar\">[!] Not calibrated - using defaults. Tap CALIBRATE below.</div>"

"<div class=\"row\">"
  "<div class=\"card\">"
    "<div class=\"lbl\">Top Tank</div>"
    "<div class=\"tank\"><div class=\"fill\" id=\"fill-top\" style=\"height:0%\"></div></div>"
    "<div class=\"tank-pct\"><span id=\"top-pct\">--</span>%</div>"
    "<div class=\"tank-cm\" id=\"top-cm\">--</div>"
  "</div>"
  "<div class=\"card\">"
    "<div class=\"lbl\">Bottom Tank</div>"
    "<div class=\"tank\"><div class=\"fill\" id=\"fill-bot\" style=\"height:0%\"></div></div>"
    "<div class=\"tank-pct\"><span id=\"bot-pct\">--</span>%</div>"
    "<div class=\"tank-cm\" id=\"bot-cm\">--</div>"
  "</div>"
"</div>"

"<div class=\"row\">"
  "<div class=\"card\" style=\"min-width:120px;max-width:170px\">"
    "<div class=\"lbl\">Temperature</div>"
    "<div class=\"temp-val\"><span id=\"tempv\">--</span><small style=\"font-size:14px;color:#2d5070\">C</small></div>"
    "<div class=\"temp-bar\"><div class=\"temp-fill\" id=\"tempbar\" style=\"width:0%\"></div></div>"
    "<div class=\"temp-lim\"><span>45C</span><span>100C</span></div>"
  "</div>"
  "<div class=\"card\">"
    "<div class=\"lbl\">Relays</div>"
    "<div class=\"relay\" id=\"r-pump\"><span class=\"rname\">PUMP</span><div class=\"rbadge\"><div class=\"dot\"></div><span>STANDBY</span></div></div>"
    "<div class=\"relay\" id=\"r-heat\"><span class=\"rname\">HEATER</span><div class=\"rbadge\"><div class=\"dot\"></div><span>STANDBY</span></div></div>"
    "<div class=\"relay\" id=\"r-sol\"><span class=\"rname\">SOLENOID</span><div class=\"rbadge\"><div class=\"dot\"></div><span>CLOSED</span></div></div>"
  "</div>"
"</div>"

"<button class=\"btn\" onclick=\"openWiz()\">&gt;&gt; CALIBRATE SENSORS</button>"

// Calibration wizard overlay
"<div class=\"ov\" id=\"ov\">"
"<div class=\"box\">"
  "<h2>[ CALIBRATION WIZARD ]</h2>"
  "<div class=\"steps\">"
    "<div class=\"st cur\" id=\"s0\"></div>"
    "<div class=\"st\" id=\"s1\"></div>"
    "<div class=\"st\" id=\"s2\"></div>"
    "<div class=\"st\" id=\"s3\"></div>"
    "<div class=\"st\" id=\"s4\"></div>"
  "</div>"

  // Step 0
  "<div class=\"ws show\" id=\"w0\">"
    "<div class=\"wtank\">TOP TANK</div>"
    "<div class=\"wsub\">STEP 1/4 &middot; LOW LEVEL</div>"
    "<div class=\"instr\">"
      "<span class=\"ico\">[HAND]</span>"
      "Hold hand at <strong>LOW</strong> water mark.<br>"
      "<small style=\"color:#2d5070\">Pump turns ON when water drops here.</small>"
    "</div>"
    "<div class=\"live\"><div class=\"live-lbl\">LIVE &middot; TOP SENSOR</div>"
    "<div><span class=\"live-num\" id=\"ld0\">--</span><span class=\"live-u\"> cm</span></div></div>"
    "<button class=\"btncap\" id=\"bc0\" onclick=\"cap('top','min',0)\">[+] CAPTURE LOW</button>"
  "</div>"

  // Step 1
  "<div class=\"ws\" id=\"w1\">"
    "<div class=\"wtank\">TOP TANK</div>"
    "<div class=\"wsub\">STEP 2/4 &middot; FULL LEVEL</div>"
    "<div class=\"instr\">"
      "<span class=\"ico\">[HAND]</span>"
      "Hold hand at <strong>FULL</strong> water mark.<br>"
      "<small style=\"color:#2d5070\">Pump stops when water reaches here.</small>"
    "</div>"
    "<div class=\"live\"><div class=\"live-lbl\">LIVE &middot; TOP SENSOR</div>"
    "<div><span class=\"live-num\" id=\"ld1\">--</span><span class=\"live-u\"> cm</span></div></div>"
    "<button class=\"btncap\" id=\"bc1\" onclick=\"cap('top','max',1)\">[+] CAPTURE FULL</button>"
  "</div>"

  // Step 2
  "<div class=\"ws\" id=\"w2\">"
    "<div class=\"wtank\">BOTTOM TANK</div>"
    "<div class=\"wsub\">STEP 3/4 &middot; LOW LEVEL</div>"
    "<div class=\"instr\">"
      "<span class=\"ico\">[HAND]</span>"
      "Hold hand at <strong>LOW</strong> water mark.<br>"
      "<small style=\"color:#2d5070\">Solenoid opens when water drops here.</small>"
    "</div>"
    "<div class=\"live\"><div class=\"live-lbl\">LIVE &middot; BOTTOM SENSOR</div>"
    "<div><span class=\"live-num\" id=\"ld2\">--</span><span class=\"live-u\"> cm</span></div></div>"
    "<button class=\"btncap\" id=\"bc2\" onclick=\"cap('bot','min',2)\">[+] CAPTURE LOW</button>"
  "</div>"

  // Step 3
  "<div class=\"ws\" id=\"w3\">"
    "<div class=\"wtank\">BOTTOM TANK</div>"
    "<div class=\"wsub\">STEP 4/4 &middot; FULL LEVEL</div>"
    "<div class=\"instr\">"
      "<span class=\"ico\">[HAND]</span>"
      "Hold hand at <strong>FULL</strong> water mark.<br>"
      "<small style=\"color:#2d5070\">Solenoid closes when water reaches here.</small>"
    "</div>"
    "<div class=\"live\"><div class=\"live-lbl\">LIVE &middot; BOTTOM SENSOR</div>"
    "<div><span class=\"live-num\" id=\"ld3\">--</span><span class=\"live-u\"> cm</span></div></div>"
    "<button class=\"btncap\" id=\"bc3\" onclick=\"cap('bot','max',3)\">[+] CAPTURE FULL</button>"
  "</div>"

  // Step 4 - done
  "<div class=\"ws\" id=\"w4\">"
    "<div style=\"text-align:center;font-size:32px;margin-bottom:10px\">[OK]</div>"
    "<div style=\"font-size:13px;color:#00ff88;text-align:center;margin-bottom:4px\">CALIBRATION COMPLETE</div>"
    "<div style=\"font-size:10px;color:#2d5070;text-align:center;margin-bottom:14px\">Saved to EEPROM.</div>"
    "<div id=\"sumtbl\" style=\"margin-bottom:16px\"></div>"
    "<button class=\"btndone\" onclick=\"closeWiz()\">CLOSE &amp; APPLY</button>"
  "</div>"

"</div>"
"</div>"

"<script>"
"var step=0,capt={},poll=null,ws2;"
"function initWS(){"
  "ws2=new WebSocket('ws://'+location.hostname+'/ws');"
  "ws2.onopen=function(){setC(true)};"
  "ws2.onclose=function(){setC(false);setTimeout(initWS,3000)};"
  "ws2.onmessage=function(e){try{draw(JSON.parse(e.data))}catch(x){}};"
"}"
"function setC(ok){"
  "document.getElementById('pd').className=ok?'pd':'pd off';"
  "document.getElementById('cs').textContent=ok?'LIVE':'RECONNECTING';"
"}"
"function draw(d){"
  "setTank('top',d.topPct,d.topDist);"
  "setTank('bot',d.botPct,d.botDist);"
  "var t=d.temp>0?d.temp:0;"
  "document.getElementById('tempv').textContent=t>0?t.toFixed(1):'--';"
  "document.getElementById('tempbar').style.width=Math.min(t/120*100,100)+'%';"
  "document.getElementById('tempbar').style.background=d.heater?"
    "'linear-gradient(90deg,#ff4400,#ff0044)':'linear-gradient(90deg,#0055ff,#00d4ff)';"
  "setR('r-pump',d.pump,d.pump?'RUNNING':'STANDBY');"
  "setR('r-heat',d.heater,d.heater?'HEATING':'STANDBY');"
  "setR('r-sol',d.solenoid,d.solenoid?'OPEN':'CLOSED');"
  "document.getElementById('warnbar').className=d.calibrated?'warn':'warn show';"
"}"
"function setTank(id,pct,dist){"
  "document.getElementById('fill-'+id).style.height=(pct||0)+'%';"
  "document.getElementById(id+'-pct').textContent=pct>=0?pct:'--';"
  "document.getElementById(id+'-cm').textContent=dist>0?dist.toFixed(1)+' cm':'No reading';"
"}"
"function setR(id,on,lbl){"
  "var el=document.getElementById(id);"
  "el.className=on?'relay on':'relay';"
  "el.querySelector('.rbadge span').textContent=lbl;"
"}"
"function openWiz(){step=0;capt={};goStep(0);document.getElementById('ov').className='ov show';startPoll();}"
"function closeWiz(){document.getElementById('ov').className='ov';stopPoll();}"
"function goStep(n){"
  "step=n;"
  "for(var i=0;i<5;i++){"
    "document.getElementById('w'+i).className=i===n?'ws show':'ws';"
    "var s=document.getElementById('s'+i);"
    "s.className=i<n?'st done':i===n?'st cur':'st';"
  "}"
"}"
"function startPoll(){"
  "stopPoll();"
  "poll=setInterval(function(){"
    "var tank=step<2?'top':'bot';"
    "fetch('/api/distance/'+tank).then(function(r){return r.json();}).then(function(d){"
      "var v=d.cm>0?d.cm.toFixed(1):'--';"
      "document.getElementById('ld'+step).textContent=v;"
    "}).catch(function(){});"
  "},500);"
"}"
"function stopPoll(){if(poll){clearInterval(poll);poll=null;}}"
"function cap(tank,pos,sn){"
  "var btn=document.getElementById('bc'+sn);"
  "btn.disabled=true;btn.textContent='...Capturing...';"
  "fetch('/api/calib/'+tank+'/'+pos,{method:'POST'})"
    ".then(function(r){return r.json();})"
    ".then(function(d){"
      "if(d.ok){"
        "capt[tank+'_'+pos]=d.value;"
        "btn.textContent='Captured: '+d.value.toFixed(1)+' cm';"
        "setTimeout(function(){"
          "btn.disabled=false;"
          "var nx=sn+1;"
          "if(nx===4){stopPoll();buildSum();}"
          "goStep(nx);"
        "},700);"
      "}else{"
        "alert('No reading - move hand closer and retry.');"
        "btn.disabled=false;"
        "btn.textContent=pos==='min'?'[+] CAPTURE LOW':'[+] CAPTURE FULL';"
      "}"
    "})"
    ".catch(function(){alert('Connection error.');btn.disabled=false;});"
"}"
"function buildSum(){"
  "var f=function(v){return v!==undefined?v.toFixed(1)+' cm':'--';};"
  "document.getElementById('sumtbl').innerHTML="
    "'<div class=\"sumrow\"><span class=\"sk\">Top LOW</span><span class=\"sv\">'+f(capt.top_min)+'</span></div>'"
    "+'<div class=\"sumrow\"><span class=\"sk\">Top FULL</span><span class=\"sv\">'+f(capt.top_max)+'</span></div>'"
    "+'<div class=\"sumrow\"><span class=\"sk\">Bottom LOW</span><span class=\"sv\">'+f(capt.bot_min)+'</span></div>'"
    "+'<div class=\"sumrow\"><span class=\"sk\">Bottom FULL</span><span class=\"sv\">'+f(capt.bot_max)+'</span></div>'"
    "+'<div class=\"sumrow\"><span class=\"sk\" style=\"color:#00ff88\">Saved to EEPROM</span><span class=\"sv\">OK</span></div>';"
"}"
"initWS();"
"</script>"
"</body>"
"</html>";

// =============================================================
float readDistance(int trig, int echo) {
  digitalWrite(trig, LOW);  delayMicroseconds(2);
  digitalWrite(trig, HIGH); delayMicroseconds(10);
  digitalWrite(trig, LOW);
  long d = pulseIn(echo, HIGH, 30000UL);
  return d == 0 ? -1.0f : d * 0.034f / 2.0f;
}
void setRelay(int pin, bool on) { digitalWrite(pin, on ? RELAY_ON : RELAY_OFF); }

void loadPrefs() {
  prefs.begin("aqua", true);
  topMin = prefs.getFloat("topMin", 20); topMax = prefs.getFloat("topMax", 5);
  botMin = prefs.getFloat("botMin", 15); botMax = prefs.getFloat("botMax", 3);
  calibrated = prefs.getBool("calib", false);
  prefs.end();
  Serial.printf("[PREFS] tMin=%.1f tMax=%.1f bMin=%.1f bMax=%.1f cal=%d\n",
    topMin, topMax, botMin, botMax, (int)calibrated);
}
void savePrefs() {
  prefs.begin("aqua", false);
  prefs.putFloat("topMin", topMin); prefs.putFloat("topMax", topMax);
  prefs.putFloat("botMin", botMin); prefs.putFloat("botMax", botMax);
  prefs.putBool("calib", true); prefs.end();
  calibrated = true;
  Serial.println("[PREFS] Saved.");
}

String buildJSON() {
  float tr = topMin - topMax, br = botMin - botMax;
  int tp = (tr > 0 && topDist > 0) ? (int)constrain(100*(topMin-topDist)/tr, 0, 100) : 0;
  int bp = (br > 0 && botDist > 0) ? (int)constrain(100*(botMin-botDist)/br, 0, 100) : 0;
  StaticJsonDocument<256> doc;
  doc["topDist"]    = topDist > 0 ? (float)(roundf(topDist*10)/10) : -1;
  doc["topPct"]     = tp;
  doc["botDist"]    = botDist > 0 ? (float)(roundf(botDist*10)/10) : -1;
  doc["botPct"]     = bp;
  doc["temp"]       = (float)(roundf(tempC*10)/10);
  doc["heater"]     = heaterOn;
  doc["pump"]       = pumpOn;
  doc["solenoid"]   = solOn;
  doc["calibrated"] = calibrated;
  String s; serializeJson(doc, s); return s;
}

void onWS(AsyncWebSocket*, AsyncWebSocketClient* c, AwsEventType t, void*, uint8_t*, size_t) {
  if (t == WS_EVT_CONNECT)    { Serial.printf("[WS] #%u connected\n", c->id()); c->text(buildJSON()); }
  else if (t == WS_EVT_DISCONNECT) { Serial.printf("[WS] #%u disconnected\n", c->id()); }
}

// =============================================================
void setup() {
  Serial.begin(115200);
  Serial.println("\n=== AQUA PURIFIER PRO v4 ===");

  pinMode(TOP_TRIG, OUTPUT); pinMode(TOP_ECHO, INPUT);
  pinMode(BOT_TRIG, OUTPUT); pinMode(BOT_ECHO, INPUT);
  pinMode(HEATER_RELAY,   OUTPUT); digitalWrite(HEATER_RELAY,   RELAY_OFF);
  pinMode(SOLENOID_RELAY, OUTPUT); digitalWrite(SOLENOID_RELAY, RELAY_OFF);
  pinMode(PUMP_RELAY,     OUTPUT); digitalWrite(PUMP_RELAY,     RELAY_OFF);

  loadPrefs();
  delay(500);

  // Warm-up read so cache is populated before first client connects
  topDist = readDistance(TOP_TRIG, TOP_ECHO); delay(30);
  botDist = readDistance(BOT_TRIG, BOT_ECHO);
  tempC   = tc.readCelsius();
  Serial.printf("[INIT] top=%.1f bot=%.1f temp=%.1f\n", topDist, botDist, tempC);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  Serial.printf("[AP] SSID=%s  IP=%s\n", AP_SSID, WiFi.softAPIP().toString().c_str());

  ws.onEvent(onWS);
  server.addHandler(&ws);

  server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send_P(200, "text/html", HTML);
  });
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "application/json", buildJSON());
  });

  // Distance endpoints - return CACHED value, no GPIO conflict
  server.on("/api/distance/top", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "application/json", "{\"cm\":" + String((float)topDist, 1) + "}");
  });
  server.on("/api/distance/bot", HTTP_GET, [](AsyncWebServerRequest* r) {
    r->send(200, "application/json", "{\"cm\":" + String((float)botDist, 1) + "}");
  });

  // Calibration endpoints - snapshot the stable cache
  server.on("/api/calib/top/min", HTTP_POST, [](AsyncWebServerRequest* r) {
    busy = true; delay(5); float d = topDist; busy = false;
    if (d > 0) { topMin = d; savePrefs(); r->send(200, "application/json", "{\"ok\":true,\"value\":" + String(d,1) + "}"); }
    else r->send(200, "application/json", "{\"ok\":false}");
  });
  server.on("/api/calib/top/max", HTTP_POST, [](AsyncWebServerRequest* r) {
    busy = true; delay(5); float d = topDist; busy = false;
    if (d > 0) { topMax = d; savePrefs(); r->send(200, "application/json", "{\"ok\":true,\"value\":" + String(d,1) + "}"); }
    else r->send(200, "application/json", "{\"ok\":false}");
  });
  server.on("/api/calib/bot/min", HTTP_POST, [](AsyncWebServerRequest* r) {
    busy = true; delay(5); float d = botDist; busy = false;
    if (d > 0) { botMin = d; savePrefs(); r->send(200, "application/json", "{\"ok\":true,\"value\":" + String(d,1) + "}"); }
    else r->send(200, "application/json", "{\"ok\":false}");
  });
  server.on("/api/calib/bot/max", HTTP_POST, [](AsyncWebServerRequest* r) {
    busy = true; delay(5); float d = botDist; busy = false;
    if (d > 0) { botMax = d; savePrefs(); r->send(200, "application/json", "{\"ok\":true,\"value\":" + String(d,1) + "}"); }
    else r->send(200, "application/json", "{\"ok\":false}");
  });

  server.onNotFound([](AsyncWebServerRequest* r) { r->send(404, "text/plain", "Not found"); });
  server.begin();
  Serial.println("[HTTP] Ready -> http://192.168.4.1\n");
}

// =============================================================
//  PERCENTAGE THRESHOLDS
//  Pump ON  when top tank  < 30%,  OFF when top tank  = 100%
//  Solenoid ON when bot tank < 30%, OFF when bot tank = 100%
//  Heater ON when temp < 45C,       OFF when temp >= 100C
// =============================================================
#define PCT_LOW   30    // % - trigger pump / solenoid ON below this
#define PCT_FULL  100   // % - turn OFF when tank reaches this

void loop() {
  ws.cleanupClients();

  // Read sensors (skipped if HTTP calibration capture is in progress)
  if (!busy) {
    topDist = readDistance(TOP_TRIG, TOP_ECHO);
    delay(30);  // prevent ultrasonic cross-talk
    if (!busy) botDist = readDistance(BOT_TRIG, BOT_ECHO);
    tempC = tc.readCelsius();
  }

  // -- Calculate fill percentages ------------------------------
  // Sensor mounted at TOP of tank, reads DOWN to water surface.
  // Larger distance = less water.  Formula maps distance to 0-100%.
  float tRange = topMin - topMax;   // cm range between empty and full
  float bRange = botMin - botMax;

  int topPct = (tRange > 0 && topDist > 0)
    ? (int)constrain(100.0f * (topMin - topDist) / tRange, 0, 100) : 0;
  int botPct = (bRange > 0 && botDist > 0)
    ? (int)constrain(100.0f * (botMin - botDist) / bRange, 0, 100) : 0;

  // -- PUMP - fills top tank ------------------------------------
  // Turn ON when water drops below 30%, turn OFF when tank is full
  if (topDist > 0) {
    if (!pumpOn && topPct < PCT_LOW) {
      pumpOn = true;
      Serial.printf("[PUMP] ON  - top tank %d%% (below %d%%)\n", topPct, PCT_LOW);
    }
    if (pumpOn && topPct >= PCT_FULL) {
      pumpOn = false;
      Serial.printf("[PUMP] OFF - top tank %d%% (full)\n", topPct);
    }
  }
  setRelay(PUMP_RELAY, pumpOn);

  // -- HEATER - heats top tank water ---------------------------
  // Turn ON when temp drops below 45C, turn OFF when reaches 100C
  if (!isnan(tempC) && tempC > 0) {
    if (!heaterOn && tempC < TEMP_LOW) {
      heaterOn = true;
      Serial.printf("[HEAT] ON  - temp %.1fC (below %.0fC)\n", tempC, TEMP_LOW);
    }
    if (heaterOn && tempC >= TEMP_HIGH) {
      heaterOn = false;
      Serial.printf("[HEAT] OFF - temp %.1fC (reached %.0fC)\n", tempC, TEMP_HIGH);
    }
  } else if (heaterOn) {
    heaterOn = false;
    Serial.println("[HEAT] OFF - sensor error, safety shutdown!");
  }
  setRelay(HEATER_RELAY, heaterOn);

  // -- SOLENOID - fills bottom tank ----------------------------
  // Turn ON when bottom tank drops below 30%, turn OFF when full
  if (botDist > 0) {
    if (!solOn && botPct < PCT_LOW) {
      solOn = true;
      Serial.printf("[SOL] OPEN  - bot tank %d%% (below %d%%)\n", botPct, PCT_LOW);
    }
    if (solOn && botPct >= PCT_FULL) {
      solOn = false;
      Serial.printf("[SOL] CLOSE - bot tank %d%% (full)\n", botPct);
    }
  }
  setRelay(SOLENOID_RELAY, solOn);

  // -- Broadcast status every 2s --------------------------------
  if (millis() - lastTx >= 2000) {
    lastTx = millis();
    ws.textAll(buildJSON());
  }

  delay(100);
}
