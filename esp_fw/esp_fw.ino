/*
 * T5 Cockpit — ESP8266 WiFi front-end
 *
 * Pairs with the STC15 firmware over a UART link (ESP Serial GPIO1/GPIO3 =
 * WIFI_TX/WIFI_RX header <-> STC UART1 P3.6/P3.7). The STC drives the relay,
 * LEDs, buzzer, reads the DHT11 and buttons. This ESP provides a WiFi AP and
 * a web dashboard to monitor temperature/humidity and control the outputs.
 *
 * Protocol (ASCII lines, 115200 8N1):
 *   ESP -> STC :  RELAY=1|0  RED=1|0  GREEN=1|0  BLUE=1|0  BUZZ=1|0  STATUS?
 *   STC -> ESP :  TEMP=<c>   HUM=<%>  BTN=K1|K2  RELAY=1|0 ... OK
 *
 * Board: "Generic ESP8266 Module", 4MB flash.
 */
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include "t5_config.h"

extern "C" {
  #include "user_interface.h"
}

/* Reduce the RF calibration done at every power-up. Full cal (default) causes
 * a large current spike that browns out this board's weak 3.3V rail. preinit()
 * runs before WiFi init; option 2 = calibrate VDD33 + Tx power only (much less
 * inrush) while keeping WiFi usable. */
extern "C" void preinit(void) {
  system_phy_set_powerup_option(2);
}

const char *AP_SSID = T5_AP_SSID;
const char *AP_PASS = T5_AP_PASSWORD;

ESP8266WebServer server(80);

/* cached state */
int   g_temp = -1, g_hum = -1;
bool  g_relay = false, g_red = false, g_green = false, g_blue = false, g_buzz = false;
String g_lastBtn = "-";
unsigned long g_lastRx = 0;

/* serial line assembly from STC */
String rxline;

void sendCmd(const String &s) { Serial.print(s); Serial.print('\n'); }

void applyIncoming(const String &ln) {
  g_lastRx = millis();
  if (ln.startsWith("TEMP=")) { g_temp = ln.substring(5).toInt(); }
  else if (ln.startsWith("HUM="))  { g_hum = ln.substring(4).toInt(); }
  else if (ln.startsWith("BTN="))  { g_lastBtn = ln.substring(4); }
  else if (ln.startsWith("RELAY=")) { g_relay = ln.substring(6).toInt() != 0; }
  else if (ln.startsWith("RED="))   { g_red   = ln.substring(4).toInt() != 0; }
  else if (ln.startsWith("GREEN=")) { g_green = ln.substring(6).toInt() != 0; }
  else if (ln.startsWith("BLUE="))  { g_blue  = ln.substring(5).toInt() != 0; }
  else if (ln.startsWith("BUZZ="))  { g_buzz  = ln.substring(5).toInt() != 0; }
}

void pumpSerial() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      if (rxline.length()) { applyIncoming(rxline); rxline = ""; }
    } else if (rxline.length() < 64) {
      /* ignore non-printable boot garbage */
      if (c >= 32 && c <= 126) rxline += c;
    }
  }
}

const char PAGE[] PROGMEM = R"HTML(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>T5 Cockpit</title><style>
body{font-family:system-ui,Arial;margin:0;background:#0b1020;color:#e7ecf5}
.wrap{max-width:560px;margin:0 auto;padding:18px}
h1{font-size:20px;margin:6px 0 14px}
.card{background:#151c33;border:1px solid #243154;border-radius:14px;padding:16px;margin:12px 0}
.big{font-size:40px;font-weight:700}
.row{display:flex;gap:10px;flex-wrap:wrap}
button{flex:1;min-width:120px;border:0;border-radius:12px;padding:14px;font-size:16px;font-weight:600;color:#fff;cursor:pointer;background:#2a3a5c}
.on{background:#1f7a3d}.off{background:#5a2332}.muted{color:#8aa0c8;font-size:13px}
</style></head><body><div class=wrap>
<h1>🚗 T5 Cockpit <span class=muted id=link></span></h1>
<div class=card><div class=muted>Temperatura / Umidade</div>
<div class=big><span id=t>--</span>&deg;C &nbsp; <span id=h>--</span>%</div>
<div class=muted>Último botão: <b id=btn>-</b></div></div>
<div class=card><div class=muted>Relé</div>
<div class=row><button id=br class=off onclick="cmd('relay',1)">Ligar</button>
<button class=off onclick="cmd('relay',0)">Desligar</button></div></div>
<div class=card><div class=muted>LEDs</div><div class=row>
<button id=bR onclick="tog('red')">🔴 Vermelho</button>
<button id=bG onclick="tog('green')">🟢 Verde</button>
<button id=bB onclick="tog('blue')">🔵 Azul</button></div></div>
<div class=card><div class=muted>Buzzer</div><div class=row>
<button onclick="cmd('buzz',1)">Bip ON</button>
<button onclick="cmd('buzz',0)">Bip OFF</button></div></div>
</div><script>
let st={};
function col(b,on){b.className=on?'on':'off'}
async function cmd(o,v){await fetch('/cmd?o='+o+'&v='+v);setTimeout(poll,120)}
function tog(o){cmd(o, st[o]?0:1)}
async function poll(){try{let r=await fetch('/status');st=await r.json();
document.getElementById('t').textContent=st.temp<0?'--':st.temp;
document.getElementById('h').textContent=st.hum<0?'--':st.hum;
document.getElementById('btn').textContent=st.btn;
document.getElementById('link').textContent=st.online?'● online':'○ sem STC';
col(document.getElementById('br'),st.relay);
col(document.getElementById('bR'),st.red);
col(document.getElementById('bG'),st.green);
col(document.getElementById('bB'),st.blue);
}catch(e){}}
setInterval(poll,1000);poll();
</script></body></html>)HTML";

void handleRoot() { server.send_P(200, "text/html", PAGE); }

void handleStatus() {
  bool online = (g_lastRx != 0) && (millis() - g_lastRx) < 5000;
  String j = "{";
  j += "\"temp\":" + String(g_temp) + ",";
  j += "\"hum\":" + String(g_hum) + ",";
  j += "\"relay\":" + String(g_relay ? 1 : 0) + ",";
  j += "\"red\":" + String(g_red ? 1 : 0) + ",";
  j += "\"green\":" + String(g_green ? 1 : 0) + ",";
  j += "\"blue\":" + String(g_blue ? 1 : 0) + ",";
  j += "\"buzz\":" + String(g_buzz ? 1 : 0) + ",";
  j += "\"btn\":\"" + g_lastBtn + "\",";
  j += "\"online\":" + String(online ? 1 : 0);
  j += "}";
  server.send(200, "application/json", j);
}

void handleCmd() {
  String o = server.arg("o");
  int v = server.arg("v").toInt();
  String name;
  if (o == "relay") { name = "RELAY"; g_relay = v; }
  else if (o == "red")   { name = "RED";   g_red = v; }
  else if (o == "green") { name = "GREEN"; g_green = v; }
  else if (o == "blue")  { name = "BLUE";  g_blue = v; }
  else if (o == "buzz")  { name = "BUZZ";  g_buzz = v; }
  else { server.send(400, "text/plain", "bad"); return; }
  sendCmd(name + "=" + String(v ? 1 : 0));
  server.send(200, "text/plain", "ok");
}

void setup() {
  Serial.begin(115200);
  delay(300);                 /* let the soft-started rail settle */
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  WiFi.setOutputPower(0);     /* lowest TX power -> least current (anti-brownout) */
  delay(50);
  WiFi.softAP(AP_SSID, AP_PASS, 1, 0, 4);  /* channel 1, visible, max 4 clients */
  delay(50);

  server.on("/", handleRoot);
  server.on("/status", handleStatus);
  server.on("/cmd", handleCmd);
  server.begin();

  sendCmd("STATUS?");
}

unsigned long lastPoll = 0;
void loop() {
  pumpSerial();
  server.handleClient();
  if (millis() - lastPoll > 3000) {
    lastPoll = millis();
    sendCmd("STATUS?");
  }
}
