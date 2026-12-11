#include <WiFi.h>
#include <WebServer.h>
#include <math.h>

const char* AP_SSID = "TRUCK_SAFE_01";
const char* AP_PASSWORD = "12345678";
WebServer server(80);

#define LEFT_TRIG 5
#define LEFT_ECHO 18
#define REAR_TRIG 19
#define REAR_ECHO 21
#define RIGHT_TRIG 22
#define RIGHT_ECHO 23
#define LEFT_LED 25
#define REAR_LED 26
#define RIGHT_LED 27
#define TEST_LED 32

float leftWarning=300, leftDanger=100;
float rearWarning=250, rearDanger=80;
float rightWarning=300, rightDanger=100;
float leftDistance=999, rearDistance=999, rightDistance=999;
bool testLED=false, hazard=false;
uint8_t brightness=255;
unsigned long blinkAt=0;
const uint8_t LOG_MAX=60;
struct DangerEvent {uint32_t seconds; uint16_t cm; uint8_t zone;};
DangerEvent events[LOG_MAX];
uint8_t eventCount=0, eventHead=0;
uint32_t phoneEpoch=0, syncMillis=0;
bool wasDanger[3]={false,false,false};
void recordDanger(uint8_t z,float distance,float threshold){
  bool now=distance!=999 && distance<=threshold;
  if(now && !wasDanger[z]){
    events[eventHead]={phoneEpoch ? phoneEpoch+(uint32_t)((millis()-syncMillis)/1000) : 0,(uint16_t)roundf(distance),z};
    eventHead=(eventHead+1)%LOG_MAX;
    if(eventCount<LOG_MAX)eventCount++;
  }
  wasDanger[z]=now;
}
void driveTest(){
  bool lit=testLED && (!hazard || ((millis()-blinkAt)/1000)%2==0);
  ledcWrite(0,lit?brightness:0);
}
void handleClock(){
  if(server.hasArg("t")){phoneEpoch=(uint32_t)strtoul(server.arg("t").c_str(),nullptr,10);syncMillis=millis();}
  server.send(200,"text/plain","OK");
}
void handleEvents(){
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200,"application/json","[");
  for(uint8_t i=0;i<eventCount;i++){
    uint8_t index=(eventHead+LOG_MAX-eventCount+i)%LOG_MAX;
    DangerEvent &e=events[index];
    String item=(i?",":"")+String("{\"time\":")+String(e.seconds)+",\"zone\":"+String(e.zone)+",\"cm\":"+String(e.cm)+"}";
    server.sendContent(item);
  }
  server.sendContent("]");server.sendContent("");
}
void handleResetLog(){eventCount=0;eventHead=0;server.send(200,"text/plain","Cleared");}
void handleHazard(){hazard=server.arg("on")=="1";blinkAt=millis();driveTest();server.send(200,"text/plain","OK");}
void handleBrightness(){if(server.hasArg("v")){brightness=(uint8_t)constrain(server.arg("v").toInt(),0,255);driveTest();}server.send(200,"text/plain","OK");}

unsigned long lastSample=0;
uint8_t sampleIndex=0;

float readDistance(int trigPin,int echoPin){
  digitalWrite(trigPin,LOW); delayMicroseconds(3);
  digitalWrite(trigPin,HIGH); delayMicroseconds(10);
  digitalWrite(trigPin,LOW);
  unsigned long duration=pulseIn(echoPin,HIGH,30000UL);
  if(!duration) return 999;
  float d=duration*0.0343f/2.0f;
  return (d>=2 && d<=400)?d:999;
}
const char* getStatus(float distance,float warning,float danger){
  if(distance==999) return "UNKNOWN";
  if(distance<=danger) return "DANGER";
  if(distance<=warning) return "CAUTION";
  return "SAFE";
}
void updateLED(float distance,float warning,int pin){
  digitalWrite(pin,distance!=999 && distance<=warning ? HIGH:LOW);
}
void handleData(){
  server.sendHeader("Cache-Control","no-store, max-age=0");
  String j="{";
  j+="\"left\":"+String(leftDistance,1)+",\"rear\":"+String(rearDistance,1)+",\"right\":"+String(rightDistance,1)+",";
  j+="\"leftStatus\":\""+String(getStatus(leftDistance,leftWarning,leftDanger))+"\",";
  j+="\"rearStatus\":\""+String(getStatus(rearDistance,rearWarning,rearDanger))+"\",";
  j+="\"rightStatus\":\""+String(getStatus(rightDistance,rightWarning,rightDanger))+"\",";
  j+="\"lw\":"+String(leftWarning,0)+",\"ld\":"+String(leftDanger,0)+",";
  j+="\"rw\":"+String(rearWarning,0)+",\"rd\":"+String(rearDanger,0)+",";
  j+="\"rightw\":"+String(rightWarning,0)+",\"rightd\":"+String(rightDanger,0)+",";
  j+="\"testLed\":"+String(testLED?"true":"false")+",";
  j+="\"hazard\":"+String(hazard?"true":"false")+",\"brightness\":"+String(brightness)+",\"events\":"+String(eventCount)+",";
  // temperatureRead() is supported by the classic ESP32 Arduino core.
  #if defined(CONFIG_IDF_TARGET_ESP32)
    float t=temperatureRead();
    if(isfinite(t) && t>-40 && t<125) j+="\"chipTemp\":"+String(t,1);
    else j+="\"chipTemp\":null";
  #else
    j+="\"chipTemp\":null";
  #endif
  j+="}";
  server.send(200,"application/json",j);
}
void handleSettings(){
  const char* keys[]={"lw","ld","rw","rd","rightw","rightd"};
  float* values[]={&leftWarning,&leftDanger,&rearWarning,&rearDanger,&rightWarning,&rightDanger};
  float proposed[6];
  for(int i=0;i<6;i++){
    if(!server.hasArg(keys[i])){server.send(400,"text/plain","Missing setting");return;}
    String s=server.arg(keys[i]);
    for(unsigned int k=0;k<s.length();k++) if(!isDigit(s[k]) && s[k]!='.') {server.send(400,"text/plain","Invalid number");return;}
    proposed[i]=s.toFloat();
    if(proposed[i]<2 || proposed[i]>400){server.send(400,"text/plain","Use 2 to 400 cm");return;}
  }
  for(int i=0;i<6;i+=2) if(proposed[i+1]>=proposed[i]){server.send(400,"text/plain","Danger must be below warning");return;}
  for(int i=0;i<6;i++) *values[i]=proposed[i];
  server.send(200,"text/plain","Settings saved");
}
void handleTestLED(){
  if(!server.hasArg("on") || (server.arg("on")!="0" && server.arg("on")!="1")){
    server.send(400,"text/plain","Use on=0 or on=1");return;
  }
  testLED=server.arg("on")=="1";
  driveTest();
  server.send(200,"application/json",String("{\"on\":")+(testLED?"true":"false")+"}");
}
const char PAGE[] PROGMEM=R"TRUCKHTML(
<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>ROADGUARD X2 | Live Safety Console</title>
<style>
:root{font-family:Inter,system-ui,Arial,sans-serif;color:#ecf4ff;background:#080e1b}*{box-sizing:border-box}body{margin:0;background:radial-gradient(ellipse at top,#103e43 0%,#080e1b 62%);min-height:100vh}header{border-bottom:1px solid #233650;background:#0b1425e8;padding:19px max(18px,calc((100vw - 1120px)/2));display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}.brand{font-weight:900;letter-spacing:1.4px;font-size:23px}.brand b{color:#3fffc6}.tag{font-size:11px;color:#93a9c7;letter-spacing:2px;margin-top:5px}.live{border:1px solid #2c8067;background:#0c352c;color:#62f4b9;border-radius:30px;padding:8px 13px;font-size:12px;font-weight:700}.live.off{color:#ff8e91;border-color:#823d4b;background:#381a29}main{max-width:1120px;margin:auto;padding:24px 16px 50px}.headline{display:flex;justify-content:space-between;gap:12px;align-items:center;flex-wrap:wrap;margin-bottom:20px}h1{font-size:25px;margin:0 0 5px}p{margin:0;color:#9aacc8;font-size:13px}.pill{padding:10px 16px;border:1px solid #2c4665;border-radius:30px;color:#90bbdd;font-size:12px}.layout{display:grid;grid-template-columns:1.25fr 1fr;gap:18px}.panel{background:#101b30;border:1px solid #263854;border-radius:20px;padding:22px;box-shadow:0 15px 45px #0002}.section-title{font-size:12px;color:#92a6c4;letter-spacing:2px;font-weight:800;margin:0 0 18px}.modes{display:flex;gap:8px;flex-wrap:wrap}.btn{border:1px solid #36506e;background:#182a43;color:#d7e7fa;padding:12px 15px;border-radius:11px;font-weight:800;cursor:pointer}.btn.active{background:#087e68;border-color:#3fffc6;color:white}.btn.primary{background:#087e68;border-color:#3fffc6}.btn.on{background:#167750;border-color:#3bed9c}.vehicle{position:relative;height:335px;margin:14px auto 6px;max-width:410px}.truck{position:absolute;top:39px;left:50%;transform:translateX(-50%);width:115px;height:240px;border:3px solid #7191ae;border-radius:25px 25px 15px 15px;background:linear-gradient(180deg,#51708f 0 31%,#253c56 31% 100%);box-shadow:inset 0 0 0 7px #17283d,0 15px 35px #0007}.windshield{margin:27px 12px 0;height:45px;border-radius:11px;background:#9dd9e8;opacity:.75}.trucklabel{text-align:center;margin-top:48px;font-size:11px;font-weight:900;letter-spacing:1.8px}.zone{position:absolute;min-width:104px;padding:13px 9px;border-radius:13px;text-align:center;border:1px solid #2b7259;background:#0f382d;color:#67efb2;transition:.2s}.zone small{display:block;font-weight:900;letter-spacing:1.2px;font-size:11px}.zone strong{display:block;font-size:23px;margin-top:5px}.zone em{font-size:10px;font-style:normal}.zone.left{left:0;top:105px}.zone.right{right:0;top:105px}.zone.rear{left:50%;bottom:0;transform:translateX(-50%)}.zone.caution{background:#44330f;border-color:#aa7c27;color:#ffd36a}.zone.danger{background:#5b1825;border-color:#ff596b;color:#ffb3bb;animation:flash 1s infinite}.zone.unknown{background:#293344;border-color:#56657a;color:#b3c1d1}.zone.muted{opacity:.34;animation:none}@keyframes flash{50%{box-shadow:0 0 24px #ff385e55}}.big{background:linear-gradient(140deg,#173453,#111d31);border:1px solid #2b567b;border-radius:16px;padding:24px;text-align:center;margin:16px 0}.big .name{font-size:12px;color:#90b6d3;letter-spacing:2px}.big .value{font-size:clamp(45px,7vw,76px);font-weight:900;line-height:1.2;font-variant-numeric:tabular-nums}.big .unit{font-size:16px;color:#8ea7c5}.status{font-size:12px;font-weight:900;letter-spacing:2px;color:#68f0b1}.status.danger{color:#ff667b}.status.caution{color:#ffce64}.status.unknown{color:#a6b3c6}.metric-row{display:grid;grid-template-columns:repeat(3,1fr);gap:10px;margin-top:15px}.metric{background:#15263d;border:1px solid #2c405b;padding:15px 9px;border-radius:12px;text-align:center}.metric .num{font-size:22px;font-weight:900;margin:5px 0}.metric small{color:#90a7c4;font-size:10px}.controls{display:flex;gap:10px;flex-wrap:wrap}.controls .btn{flex:1}.note{font-size:12px;color:#9cb1cd;line-height:1.6;margin-top:13px}.settings{display:grid;grid-template-columns:repeat(3,1fr);gap:12px}.setting{background:#14243b;border-radius:12px;padding:12px}.setting label{display:block;font-size:11px;color:#a8bed8;margin:8px 0 4px}.setting strong{font-size:12px}input{background:#0a1527;color:white;border:1px solid #39506c;border-radius:8px;padding:10px;width:100%;min-width:0;font-size:15px}.bottom{margin-top:18px}.foot{margin-top:20px;text-align:center;color:#7187a6;font-size:11px}@media(max-width:790px){.layout{grid-template-columns:1fr}.panel{padding:17px}.settings{grid-template-columns:1fr 1fr 1fr}}@media(max-width:420px){.zone{min-width:87px;padding:10px 4px}.zone strong{font-size:19px}.truck{width:98px}.settings{grid-template-columns:1fr}.vehicle{height:320px}}
.panel{backdrop-filter:blur(8px);box-shadow:0 14px 35px #0004}.btn:hover{filter:brightness(1.2)}.btn:focus-visible{outline:2px solid #3fffc6}.range{accent-color:#3fffc6;cursor:pointer}.eventbar{display:flex;align-items:center;justify-content:space-between;flex-wrap:wrap;gap:12px}.dangerbtn{background:#612033;border-color:#f56783}.indicator{display:inline-block;width:11px;height:11px;border-radius:50%;background:#506278;margin-right:6px}.indicator.active{background:#ff4e6c;box-shadow:0 0 15px #ff4e6c;animation:hazblink 2s steps(1) infinite}@keyframes hazblink{50%{opacity:.15}}
</style></head><body><header><div><div class="brand">ROAD<b>GUARD</b> X2</div><div class="tag">HEAVY VEHICLE · BLIND SPOT ASSIST</div></div><div id="connection" class="live off">● CONNECTING</div></header>
<main><div class="headline"><div><h1>HEAVY VEHICLE SAFETY CONSOLE</h1><p>Real-time 3-zone ultrasonic monitoring</p></div><div class="pill">ROADGUARD X2 · BUILD 2026.10.09-C</div></div>
<div class="layout"><section class="panel"><div class="section-title">01 / 360° VEHICLE RADAR</div><div class="vehicle"><div class="truck"><div class="windshield"></div><div class="trucklabel">FRONT ↑<br><br>HEAVY DUTY</div></div><div id="zone-left" class="zone left unknown"><small>LEFT</small><strong id="dist-left">--</strong><em>cm</em></div><div id="zone-right" class="zone right unknown"><small>RIGHT</small><strong id="dist-right">--</strong><em>cm</em></div><div id="zone-rear" class="zone rear unknown"><small>REAR</small><strong id="dist-rear">--</strong><em>cm</em></div></div><div class="metric-row"><div class="metric"><small>LEFT</small><div id="mini-left" class="num">--</div><small>cm</small></div><div class="metric"><small>REAR</small><div id="mini-rear" class="num">--</div><small>cm</small></div><div class="metric"><small>RIGHT</small><div id="mini-right" class="num">--</div><small>cm</small></div></div></section>
<section class="panel"><div class="section-title">02 / PRECISION FOCUS</div><div class="modes"><button class="btn active" data-mode="all" onclick="chooseMode('all')">ALL ZONES</button><button class="btn" data-mode="left" onclick="chooseMode('left')">◀ LEFT</button><button class="btn" data-mode="right" onclick="chooseMode('right')">RIGHT ▶</button><button class="btn" data-mode="rear" onclick="chooseMode('rear')">REAR ↓</button></div><div class="big"><div id="focus-name" class="name">NEAREST OBJECT</div><div><span id="focus-distance" class="value">--</span><span class="unit"> cm</span></div><div id="focus-status" class="status unknown">WAITING FOR DATA</div></div><div class="section-title">03 / WARNING CONTROL PANEL</div><div class="controls"><button class="btn primary" id="audio-btn" onclick="toggleAudio()">🔊 ENABLE AUDIO</button><button class="btn" id="led-btn" onclick="toggleLed()">💡 TEST LED OFF</button></div><div class="panel" style="padding:16px;margin-top:16px;background:#111e32"><div class="section-title">HAZARD &amp; LIGHT CONTROL</div><div class="controls"><button class="btn dangerbtn" id="hazard-btn" onclick="toggleHazard()">⚠ HAZARD OFF</button><span style="align-self:center"><span id="hazard-dot" class="indicator"></span><b id="hazard-state">STANDBY</b></span></div><label style="display:block;margin-top:18px;font-size:12px;color:#aac2dc">TEST LED INTENSITY <b id="brightness-label">100%</b></label><input class="range" id="brightness" type="range" min="0" max="255" value="255" oninput="setBrightness(this.value)" style="padding:0;margin-top:12px"><p class="note">Hazard flashes GPIO 32: 1 second ON, 1 second OFF. Turn on TEST LED to see the effect.</p></div><p class="note">Audio plays on this phone only after enabling it. In LEFT / RIGHT / REAR mode, alerts are restricted to that direction. In ALL mode, all zones are eligible.</p><div class="metric-row"><div class="metric"><small>ESP32 CHIP TEMP</small><div id="temp" class="num">--</div><small>°C estimate</small></div><div class="metric"><small>ACTIVE MODE</small><div id="mode-label" class="num" style="font-size:16px">ALL</div><small>zones</small></div><div class="metric"><small>LED TEST</small><div id="led-label" class="num" style="font-size:16px">OFF</div><small>GPIO 32</small></div></div></section></div>
<section class="panel bottom"><div class="eventbar"><div><div class="section-title" style="margin-bottom:7px">04 / DANGER EVENT RECORDER</div><p>RAM only · Last 60 danger entries · <b id="event-count">0</b> recorded</p></div><div class="controls"><button class="btn primary" onclick="downloadPDF()">⬇ DOWNLOAD PDF</button><button class="btn" onclick="clearLog()">RESET LOG</button></div></div><p class="note" id="log-info">Time synchronized from your phone when dashboard opens. A new event is recorded on entering DANGER, not on every sensor sample.</p></section><section class="panel bottom"><div class="section-title">05 / LIVE SENSOR CALIBRATION (CM)</div><div class="settings"><div class="setting"><strong>◀ LEFT SENSOR</strong><label>Warning distance</label><input id="lw" type="number" min="2" max="400" value="300"><label>Danger distance</label><input id="ld" type="number" min="2" max="400" value="100"></div><div class="setting"><strong>↓ REAR SENSOR</strong><label>Warning distance</label><input id="rw" type="number" min="2" max="400" value="250"><label>Danger distance</label><input id="rd" type="number" min="2" max="400" value="80"></div><div class="setting"><strong>RIGHT SENSOR ▶</strong><label>Warning distance</label><input id="rightw" type="number" min="2" max="400" value="300"><label>Danger distance</label><input id="rightd" type="number" min="2" max="400" value="100"></div></div><div style="margin-top:15px;display:flex;align-items:center;gap:14px;flex-wrap:wrap"><button class="btn primary" onclick="saveSettings()">SAVE THRESHOLDS</button><span id="save-result" class="note" style="margin:0">Danger must be lower than warning.</span></div></section><div class="foot">Driver assistance prototype only · Not a certified collision avoidance system</div></main>
<script>
let mode='all', audioEnabled=false, audioCtx=null, last={}, previous={}, armed={}, speakingZone=null, currentData=null, firstData=true, pending=false;
const zones=['left','rear','right'];
const names={left:'left side',rear:'rear',right:'right side'};
function chooseMode(m){mode=m;document.querySelectorAll('[data-mode]').forEach(b=>b.classList.toggle('active',b.dataset.mode===m));document.getElementById('mode-label').textContent=m.toUpperCase();resetAlerts();if(currentData) render(currentData);}
function resetAlerts(){if(window.speechSynthesis)window.speechSynthesis.cancel();speakingZone=null;zones.forEach(z=>{armed[z]=false;previous[z]='UNKNOWN';});}
function toggleAudio(){audioEnabled=!audioEnabled;if(audioEnabled){try{audioCtx=audioCtx||new (window.AudioContext||window.webkitAudioContext)();audioCtx.resume()}catch(e){};speechSynthesis.cancel()}else{resetAlerts()};document.getElementById('audio-btn').textContent=audioEnabled?'🔊 AUDIO ON':'🔇 ENABLE AUDIO';document.getElementById('audio-btn').classList.toggle('on',audioEnabled);}
function beep(){if(!audioEnabled||!audioCtx)return;try{const osc=audioCtx.createOscillator(),gain=audioCtx.createGain(),t=audioCtx.currentTime;osc.type='square';osc.frequency.value=880;gain.gain.setValueAtTime(.0001,t);gain.gain.exponentialRampToValueAtTime(.09,t+.01);gain.gain.exponentialRampToValueAtTime(.0001,t+.18);osc.connect(gain);gain.connect(audioCtx.destination);osc.start(t);osc.stop(t+.19)}catch(e){}}
function speak(z){if(!audioEnabled)return;try{speechSynthesis.cancel();const u=new SpeechSynthesisUtterance('Warning. Object detected on '+names[z]+'.');u.rate=1.07;u.onend=()=>{speakingZone=null};u.onerror=()=>{speakingZone=null};speakingZone=z;speechSynthesis.speak(u)}catch(e){}}
function processAlerts(d){if(!audioEnabled)return;const active=mode==='all'?zones:[mode];for(const z of zones){const status=d[z+'Status'];if(!active.includes(z)){previous[z]=status;continue}if(status==='SAFE'||status==='UNKNOWN'){armed[z]=true;if(speakingZone===z){speechSynthesis.cancel();speakingZone=null}}if(status==='DANGER'&&previous[z]!=='DANGER'&&armed[z]){beep();speak(z);armed[z]=false}previous[z]=status}}
function fmt(n){return n===999||n==null?'--':Number(n).toFixed(0)}
function render(d){currentData=d;document.getElementById('connection').textContent='● SYSTEM ONLINE';document.getElementById('connection').className='live';for(const z of zones){const s=d[z+'Status'].toLowerCase(),selected=mode==='all'||mode===z;document.getElementById('zone-'+z).className='zone '+z+' '+s+(selected?'':' muted');document.getElementById('dist-'+z).textContent=fmt(d[z]);document.getElementById('mini-'+z).textContent=fmt(d[z]);}let focus=mode;if(mode==='all'){const valid=zones.filter(z=>d[z]!==999);focus=valid.length?valid.reduce((a,b)=>d[a]<=d[b]?a:b):'left'}document.getElementById('focus-name').textContent=mode==='all'?'NEAREST OBJECT':mode.toUpperCase()+' DISTANCE';document.getElementById('focus-distance').textContent=mode==='all'&&zones.every(z=>d[z]===999)?'--':fmt(d[focus]);let status=d[focus+'Status'];if(mode==='all'&&zones.every(z=>d[z]===999))status='UNKNOWN';const el=document.getElementById('focus-status');el.textContent=status==='UNKNOWN'?'NO VALID ECHO':status==='DANGER'?'⚠ DANGER — OBJECT CLOSE':status==='CAUTION'?'CAUTION — OBJECT NEAR':'SAFE — CLEAR';el.className='status '+status.toLowerCase();document.getElementById('temp').textContent=d.chipTemp==null?'N/A':Number(d.chipTemp).toFixed(1);document.getElementById('led-label').textContent=d.testLed?'ON':'OFF';document.getElementById('hazard-btn').textContent=d.hazard?'⚠ HAZARD ON':'⚠ HAZARD OFF';document.getElementById('hazard-btn').classList.toggle('on',d.hazard);document.getElementById('hazard-dot').classList.toggle('active',d.hazard);document.getElementById('hazard-state').textContent=d.hazard?'FLASHING':'STANDBY';document.getElementById('event-count').textContent=d.events;document.getElementById('led-btn').textContent=d.testLed?'💡 TEST LED ON':'💡 TEST LED OFF';document.getElementById('led-btn').classList.toggle('on',d.testLed);if(firstData){document.getElementById('brightness').value=d.brightness;document.getElementById('brightness-label').textContent=Math.round(d.brightness/255*100)+'%';for(const k of ['lw','ld','rw','rd','rightw','rightd'])document.getElementById(k).value=d[k];firstData=false}processAlerts(d)}
async function poll(){if(pending)return;pending=true;try{const r=await fetch('/data',{cache:'no-store'});if(!r.ok)throw Error('Offline');render(await r.json())}catch(e){document.getElementById('connection').textContent='● CONNECTION LOST';document.getElementById('connection').className='live off';resetAlerts()}finally{pending=false}}
async function toggleLed(){try{const r=await fetch('/testled?on='+(currentData&&currentData.testLed?'0':'1'));if(!r.ok)throw Error(await r.text());await poll()}catch(e){alert('LED control failed: '+e.message)}}
async function saveSettings(){const keys=['lw','ld','rw','rd','rightw','rightd'],p=new URLSearchParams();for(const k of keys){const v=Number(document.getElementById(k).value);if(!Number.isFinite(v)||v<2||v>400){alert('Enter values between 2 and 400 cm');return}p.set(k,v)}for(const [w,d] of [['lw','ld'],['rw','rd'],['rightw','rightd']])if(Number(p.get(d))>=Number(p.get(w))){alert('Danger must be lower than warning');return}try{const r=await fetch('/settings?'+p.toString());if(!r.ok)throw Error(await r.text());document.getElementById('save-result').textContent='✓ Settings saved (until restart)'}catch(e){document.getElementById('save-result').textContent='Error: '+e.message}}
async function toggleHazard(){try{await fetch('/hazard?on='+(currentData&&currentData.hazard?'0':'1'));await poll()}catch(e){alert(e.message)}}
let brightnessDelay=0;
function setBrightness(v){document.getElementById('brightness-label').textContent=Math.round(v/255*100)+'%';clearTimeout(brightnessDelay);brightnessDelay=setTimeout(()=>fetch('/brightness?v='+v).catch(()=>{}),180)}
async function clearLog(){if(!confirm('Clear all RAM danger events?'))return;await fetch('/clearlog');await poll()}
function pdfEscape(s){return String(s).replace(/[^\x20-\x7e]/g,'?').replace(/[\()]/g,'\\$&')}
function makePDF(lines){const pages=[];for(let i=0;i<lines.length;i+=48)pages.push(lines.slice(i,i+48));if(!pages.length)pages.push(['No events']);let objects=[''];const add=x=>(objects.push(x),objects.length-1);const catalog=add('');const pagesId=add('');const font=add('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>');const ids=[];for(const linesPage of pages){let content='BT /F1 10 Tf 42 790 Td 14 TL\n';for(const line of linesPage)content+='('+pdfEscape(line)+') Tj T*\n';content+='ET';const stream=add('<< /Length '+new TextEncoder().encode(content).length+' >>\nstream\n'+content+'\nendstream');ids.push(add('<< /Type /Page /Parent '+pagesId+' 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 '+font+' 0 R >> >> /Contents '+stream+' 0 R >>'))}objects[catalog]='<< /Type /Catalog /Pages '+pagesId+' 0 R >>';objects[pagesId]='<< /Type /Pages /Count '+ids.length+' /Kids ['+ids.map(i=>i+' 0 R').join(' ')+'] >>';let out='%PDF-1.4\n',offsets=[0];const encoder=new TextEncoder();for(let i=1;i<objects.length;i++){offsets[i]=encoder.encode(out).length;out+=i+' 0 obj\n'+objects[i]+'\nendobj\n'}const start=encoder.encode(out).length;out+='xref\n0 '+objects.length+'\n0000000000 65535 f \n';for(let i=1;i<objects.length;i++)out+=String(offsets[i]).padStart(10,'0')+' 00000 n \n';out+='trailer\n<< /Size '+objects.length+' /Root '+catalog+' 0 R >>\nstartxref\n'+start+'\n%%EOF';return new Blob([out],{type:'application/pdf'})}
async function downloadPDF(){try{const r=await fetch('/events',{cache:'no-store'});if(!r.ok)throw Error('Could not load events');const events=await r.json();const now=new Date(),stamp=now.getFullYear()+'-'+String(now.getMonth()+1).padStart(2,'0')+'-'+String(now.getDate()).padStart(2,'0')+'_'+String(now.getHours()).padStart(2,'0')+'-'+String(now.getMinutes()).padStart(2,'0')+'-'+String(now.getSeconds()).padStart(2,'0');const lines=['ROADGUARD X2 - DANGER DETECTION REPORT','Report generated: '+now.toLocaleString(),'Total retained danger events: '+events.length,'Log capacity: 60 events (RAM only)','------------------------------------------------------------'];events.forEach((e,i)=>lines.push(String(i+1).padStart(2,'0')+'  '+(e.time?new Date(e.time*1000).toLocaleString():'Time not synced')+'  '+['LEFT','REAR','RIGHT'][e.zone]+'  '+e.cm+' cm  DANGER'));if(!events.length)lines.push('No danger events recorded.');lines.push('','Prototype driver assistance - not certified safety equipment.');const url=URL.createObjectURL(makePDF(lines)),a=document.createElement('a');a.href=url;a.download='ROADGUARD_X2_'+stamp+'.pdf';document.body.appendChild(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(url),5000)}catch(e){alert('PDF failed: '+e.message)}}
fetch('/clock?t='+Math.floor(Date.now()/1000)).catch(()=>{});
setInterval(poll,650);poll();
</script></body></html>
)TRUCKHTML";
void handleRoot(){
  server.sendHeader("Cache-Control","no-store, no-cache, must-revalidate, max-age=0");
  server.sendHeader("Pragma","no-cache");
  server.sendHeader("Expires","0");
  server.send_P(200,"text/html; charset=utf-8",PAGE);
}
void setup(){
  Serial.begin(115200);
  pinMode(LEFT_TRIG,OUTPUT);pinMode(LEFT_ECHO,INPUT);
  pinMode(REAR_TRIG,OUTPUT);pinMode(REAR_ECHO,INPUT);
  pinMode(RIGHT_TRIG,OUTPUT);pinMode(RIGHT_ECHO,INPUT);
  pinMode(LEFT_LED,OUTPUT);pinMode(REAR_LED,OUTPUT);pinMode(RIGHT_LED,OUTPUT);pinMode(TEST_LED,OUTPUT);
  digitalWrite(LEFT_LED,LOW);digitalWrite(REAR_LED,LOW);digitalWrite(RIGHT_LED,LOW);
  ledcSetup(0,1000,8);ledcAttachPin(TEST_LED,0);driveTest();
  WiFi.mode(WIFI_AP);WiFi.softAP(AP_SSID,AP_PASSWORD);
  server.on("/",HTTP_GET,handleRoot);server.on("/data",HTTP_GET,handleData);
  server.on("/version",HTTP_GET,[](){server.send(200,"text/plain","ROADGUARD X2 BUILD 2026.10.09-C");});
  server.on("/settings",HTTP_GET,handleSettings);server.on("/testled",HTTP_GET,handleTestLED);
  server.on("/clock",HTTP_GET,handleClock);server.on("/events",HTTP_GET,handleEvents);
  server.on("/clearlog",HTTP_GET,handleResetLog);server.on("/hazard",HTTP_GET,handleHazard);
  server.on("/brightness",HTTP_GET,handleBrightness);
  server.onNotFound([](){server.sendHeader("Location","/",true);server.send(302,"text/plain","");});
  server.begin();
  Serial.println("TruckSafe Pro started");Serial.print("SSID: ");Serial.println(AP_SSID);
  Serial.print("Dashboard: http://");Serial.println(WiFi.softAPIP());
}
void loop(){
  server.handleClient();
  if(testLED && hazard)driveTest();
  if(millis()-lastSample>=65){
    lastSample=millis();
    if(sampleIndex==0){leftDistance=readDistance(LEFT_TRIG,LEFT_ECHO);updateLED(leftDistance,leftWarning,LEFT_LED);recordDanger(0,leftDistance,leftDanger);}
    else if(sampleIndex==1){rearDistance=readDistance(REAR_TRIG,REAR_ECHO);updateLED(rearDistance,rearWarning,REAR_LED);recordDanger(1,rearDistance,rearDanger);}
    else{rightDistance=readDistance(RIGHT_TRIG,RIGHT_ECHO);updateLED(rightDistance,rightWarning,RIGHT_LED);recordDanger(2,rightDistance,rightDanger);}
    sampleIndex=(sampleIndex+1)%3;
  }
}