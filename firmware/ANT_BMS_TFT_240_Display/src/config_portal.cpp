#include "config_portal.h"

#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <stdio.h>
#include <string.h>

#include "bms_target.h"
#include "config.h"
#include "target_store.h"
#include "usb_log.h"

namespace ConfigPortal {
namespace {

constexpr size_t kDeviceCapacity = Config::MaxVisibleBleDevices;
constexpr uint32_t kDeviceStaleMs = Config::ScanResultsStaleMs;
constexpr uint8_t kApChannel = 1;

struct ScanEntry {
  char name[48] = {};
  char address[18] = {};
  uint8_t addressType = 0;
  int16_t rssi = -127;
  uint32_t seenAt = 0;
};

WebServer server(80);
ScanEntry devices[kDeviceCapacity] = {};
size_t deviceCount = 0;
size_t nextReplacement = 0;
portMUX_TYPE devicesMux = portMUX_INITIALIZER_UNLOCKED;
uint32_t sessionToken = 0;
uint32_t restartAt = 0;
volatile bool active = false;
volatile bool bleScanning = false;
TargetStore::Target configuredTarget;

const char kPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><meta name="theme-color" content="#101a23"><title>ANT TFT 设置</title>
<style>
:root{color-scheme:dark;--bg:#101a23;--card:#1a2935;--line:#2e4352;--blue:#45a3ff;--muted:#9ab0bf;--green:#49d4a0}*{box-sizing:border-box}body{margin:0;background:linear-gradient(150deg,#142534,#0d151d 70%);color:#f0f5f8;font:16px system-ui,-apple-system,"Noto Sans SC",sans-serif;min-height:100vh}.wrap{width:min(620px,100%);margin:auto;padding:18px 14px 36px}.head{padding:7px 3px 14px}.title{font-size:22px;font-weight:800;letter-spacing:.3px}.sub{font-size:13px;color:var(--muted);margin-top:4px}.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:15px;margin:10px 0;box-shadow:0 12px 30px #0003}.row{display:flex;align-items:center;justify-content:space-between;gap:8px}.label{font-size:14px;font-weight:750}.badge{font-size:11px;color:#bde5ff;background:#1c3b52;padding:5px 9px;border-radius:99px}.hint{color:var(--muted);font-size:12px;line-height:1.5;margin:8px 0}.input{width:100%;height:46px;padding:0 12px;border:1px solid #3d5668;border-radius:11px;background:#101a23;color:#fff;font-size:16px;margin:10px 0}.btn{border:0;border-radius:11px;background:var(--blue);color:#071725;font-weight:800;font-size:15px;min-height:44px;padding:0 14px}.btn:disabled{opacity:.42}.btn.secondary{background:#314757;color:#eff7fc}.btn.danger{background:#633c42;color:#ffe8e8}.full{width:100%;margin-top:8px}.devices{display:grid;gap:8px;margin-top:12px}.device{border:1px solid #344a5a;border-radius:12px;background:#14222d;color:#f4f8fa;text-align:left;padding:12px}.device.selected{border-color:var(--blue);box-shadow:0 0 0 1px var(--blue) inset;background:#1b3547}.name{font-weight:800;font-size:15px;overflow-wrap:anywhere}.meta{font-size:12px;color:var(--muted);margin-top:5px}.empty{color:var(--muted);text-align:center;border:1px dashed #405666;border-radius:12px;padding:18px;font-size:13px}.status{font-size:13px;min-height:20px;color:var(--muted);margin-top:9px}.status.ok{color:var(--green)}.status.bad{color:#ff9a9a}.hidden{display:none!important}.actions{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:7px}.foot{text-align:center;color:#8197a6;font-size:11px;margin-top:18px}
</style></head><body><main class="wrap"><header class="head"><div class="title">ANT TFT 配置</div><div class="sub">手机连接热点 ant-oled 后，在此动态扫描并选择保护板</div></header>
<section id="loginCard" class="card"><div class="label">设备登录</div><div class="hint">输入管理密码后查看附近 ANT 保护板。</div><input id="password" class="input" type="password" inputmode="numeric" autocomplete="current-password" placeholder="管理密码"><button id="loginBtn" class="btn full">登录</button><div id="loginStatus" class="status"></div></section>
<section id="mainCard" class="hidden"><div class="card"><div class="row"><div class="label">附近保护板</div><div id="scanBadge" class="badge">BLE 扫描中</div></div><div class="hint">列表持续刷新。设备按原项目规则筛选：名称包含 ANT@ 或以 ANT 开头。</div><div id="deviceList" class="devices"><div class="empty">正在搜索 ANT 设备…</div></div><div id="selectionStatus" class="status">请选择要连接的保护板</div><button id="saveBtn" class="btn full" disabled>保存选择并连接</button><div id="saveStatus" class="status"></div></div><div class="card"><div class="label">退出配置</div><div class="hint">设备将重启并继续扫描、连接已保存的保护板。</div><button id="exitBtn" class="btn secondary full">退出并返回监测</button></div></section><div class="foot">Wi‑Fi 热点与 BLE 扫描同时运行</div></main>
<script>
(()=>{'use strict';const $=id=>document.getElementById(id);let key=sessionStorage.getItem('antKey')||'',selected=null,latest=[];
const form=o=>Object.keys(o).map(k=>encodeURIComponent(k)+'='+encodeURIComponent(o[k])).join('&');
async function post(path,data){const r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:form(data)});return [r,await r.json()]}
function signed(data){return Object.assign({key},data||{})}
function showMain(){ $('loginCard').classList.add('hidden');$('mainCard').classList.remove('hidden');refresh();setInterval(refresh,1000) }
async function login(){const status=$('loginStatus');status.className='status';status.textContent='正在登录…';try{const [r,d]=await post('/api/login',{password:$('password').value});if(!r.ok||!d.ok)throw Error(d.message||'密码不正确');key=d.key;sessionStorage.setItem('antKey',key);showMain()}catch(e){status.className='status bad';status.textContent=e.message}}
function render(devices,storedAddress,scanning){latest=devices;if(!selected&&storedAddress)selected=devices.find(d=>d.address===storedAddress)||null;const list=$('deviceList');list.replaceChildren();if(!devices.length){const empty=document.createElement('div');empty.className='empty';empty.textContent=scanning?'暂未发现 ANT 设备，扫描仍在继续…':'BLE 扫描正在恢复，请稍候…';list.appendChild(empty)}devices.forEach(d=>{const b=document.createElement('button');b.className='device'+(selected&&selected.address===d.address?' selected':'');b.type='button';const n=document.createElement('div');n.className='name';n.textContent=d.name||'ANT 设备';const m=document.createElement('div');m.className='meta';m.textContent=d.address+' · RSSI '+d.rssi+' dBm · '+Math.floor(d.ageMs/1000)+' 秒前';b.append(n,m);b.onclick=()=>{selected=d;render(latest,storedAddress,scanning);$('selectionStatus').textContent='已选择 '+(d.name||d.address);$('saveBtn').disabled=false};list.appendChild(b)});if(selected&&!devices.some(d=>d.address===selected.address)){selected=null;$('saveBtn').disabled=true;$('selectionStatus').textContent='所选设备已离开扫描范围，请重新选择'}else if(selected){$('selectionStatus').textContent='当前选择：'+(selected.name||selected.address);$('saveBtn').disabled=false}$('scanBadge').textContent=(scanning?'BLE 扫描中':'BLE 扫描恢复中')+' · '+devices.length+' 台';}
async function refresh(){try{const r=await fetch('/api/devices?key='+encodeURIComponent(key),{cache:'no-store'});const d=await r.json();if(r.status===401){sessionStorage.removeItem('antKey');key='';$('mainCard').classList.add('hidden');$('loginCard').classList.remove('hidden');return}if(!r.ok)throw Error(d.message||'读取失败');render(d.devices||[],d.selectedAddress||'',!!d.scanning)}catch(e){$('scanBadge').textContent='连接中断';$('saveStatus').textContent=e.message}}
async function save(){if(!selected)return;$('saveBtn').disabled=true;$('saveStatus').className='status';$('saveStatus').textContent='正在保存…';try{const [r,d]=await post('/api/save',signed({address:selected.address}));if(!r.ok||!d.ok)throw Error(d.message||'保存失败');$('saveStatus').className='status ok';$('saveStatus').textContent='已保存，设备正在重启并连接保护板';setTimeout(()=>location.reload(),4000)}catch(e){$('saveStatus').className='status bad';$('saveStatus').textContent=e.message;$('saveBtn').disabled=false}}
async function exit(){try{await post('/api/exit',signed({}));$('saveStatus').textContent='设备正在退出配置并重启'}catch(e){$('saveStatus').textContent=e.message}}
$('loginBtn').onclick=login;$('password').onkeydown=e=>{if(e.key==='Enter')login()};$('saveBtn').onclick=save;$('exitBtn').onclick=exit;if(key)showMain();
})();
</script></body></html>)HTML";

void appendJsonString(String &json, const char *text) {
  json += '"';
  if (text != nullptr) {
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(text);
         *p != 0U; ++p) {
      switch (*p) {
        case '"': json += "\\\""; break;
        case '\\': json += "\\\\"; break;
        case '\n': json += "\\n"; break;
        case '\r': json += "\\r"; break;
        case '\t': json += "\\t"; break;
        default:
          if (*p >= 0x20U) json += static_cast<char>(*p);
          break;
      }
    }
  }
  json += '"';
}

bool hasSession() {
  if (sessionToken == 0U || !server.hasArg("key")) return false;
  char expected[9] = {};
  snprintf(expected, sizeof(expected), "%08lx",
           static_cast<unsigned long>(sessionToken));
  return server.arg("key") == expected;
}

void requireSession() {
  server.send(401, "application/json; charset=utf-8",
              "{\"ok\":false,\"message\":\"请重新登录\"}");
}

void handleLogin() {
  if (!server.hasArg("password") ||
      server.arg("password") != Config::ConfigPortalAdminPassword) {
    server.send(401, "application/json; charset=utf-8",
                "{\"ok\":false,\"message\":\"密码错误\"}");
    return;
  }
  sessionToken = esp_random();
  if (sessionToken == 0U) sessionToken = 1U;
  char response[80] = {};
  snprintf(response, sizeof(response), "{\"ok\":true,\"key\":\"%08lx\"}",
           static_cast<unsigned long>(sessionToken));
  server.send(200, "application/json; charset=utf-8", response);
}

void handleDevices() {
  if (!hasSession()) return requireSession();
  const uint32_t now = millis();
  String json;
  json.reserve(1800);
  json = "{\"ok\":true,\"scanning\":";
  json += bleScanning ? "true,\"selectedAddress\":" : "false,\"selectedAddress\":";
  appendJsonString(json, configuredTarget.address);
  json += ",\"devices\":[";

  ScanEntry snapshot[kDeviceCapacity] = {};
  size_t snapshotCount = 0;
  portENTER_CRITICAL(&devicesMux);
  snapshotCount = deviceCount;
  memcpy(snapshot, devices, sizeof(devices));
  portEXIT_CRITICAL(&devicesMux);

  bool first = true;
  for (size_t i = 0; i < snapshotCount; ++i) {
    const ScanEntry &device = snapshot[i];
    const uint32_t age = static_cast<uint32_t>(now - device.seenAt);
    if (age > kDeviceStaleMs) continue;
    if (!first) json += ',';
    first = false;
    json += "{\"name\":";
    appendJsonString(json, device.name);
    json += ",\"address\":";
    appendJsonString(json, device.address);
    json += ",\"addressType\":";
    json += String(device.addressType);
    json += ",\"rssi\":";
    json += String(device.rssi);
    json += ",\"ageMs\":";
    json += String(age);
    json += '}';
  }
  json += "]}";
  server.send(200, "application/json; charset=utf-8", json);
}

bool findRecentDevice(const char *address, ScanEntry &result) {
  if (address == nullptr || address[0] == '\0') return false;
  const uint32_t now = millis();
  bool found = false;
  portENTER_CRITICAL(&devicesMux);
  for (size_t i = 0; i < deviceCount; ++i) {
    if (static_cast<uint32_t>(now - devices[i].seenAt) > kDeviceStaleMs ||
        !BmsTarget::macEqual(address, devices[i].address)) {
      continue;
    }
    result = devices[i];
    found = true;
    break;
  }
  portEXIT_CRITICAL(&devicesMux);
  return found;
}

void scheduleRestart(const char *message) {
  server.send(200, "application/json; charset=utf-8", message);
  restartAt = millis() + 1200U;
}

void handleSave() {
  if (!hasSession()) return requireSession();
  ScanEntry selected;
  if (!findRecentDevice(server.arg("address").c_str(), selected)) {
    server.send(409, "application/json; charset=utf-8",
                "{\"ok\":false,\"message\":\"设备已不在扫描列表中，请重新选择\"}");
    return;
  }

  TargetStore::Target target;
  snprintf(target.address, sizeof(target.address), "%s", selected.address);
  snprintf(target.name, sizeof(target.name), "%s", selected.name);
  target.addressType = selected.addressType;
  if (!TargetStore::save(target)) {
    server.send(500, "application/json; charset=utf-8",
                "{\"ok\":false,\"message\":\"保存到设备存储失败\"}");
    return;
  }
  configuredTarget = target;
  UsbLog::printf("Saved ANT BMS target %s (%s), address type %u.\n",
                target.name, target.address,
                static_cast<unsigned>(target.addressType));
  scheduleRestart("{\"ok\":true,\"message\":\"已保存\"}");
}

void handleExit() {
  if (!hasSession()) return requireSession();
  scheduleRestart("{\"ok\":true,\"message\":\"正在退出配置\"}");
}

}  // namespace

bool begin() {
  if (active) return true;
  sessionToken = 0;
  restartAt = 0;
  portENTER_CRITICAL(&devicesMux);
  for (ScanEntry &device : devices) device = ScanEntry{};
  deviceCount = 0;
  nextReplacement = 0;
  portEXIT_CRITICAL(&devicesMux);

  const IPAddress localIp(192, 168, 4, 1);
  const IPAddress subnet(255, 255, 255, 0);
  WiFi.persistent(false);
  WiFi.setSleep(false);
  if (!WiFi.mode(WIFI_AP) || !WiFi.softAPConfig(localIp, localIp, subnet) ||
      !WiFi.softAP(Config::ConfigPortalSsid, Config::ConfigPortalPassword,
                   kApChannel, false, 1)) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    return false;
  }
  TargetStore::load(configuredTarget);
  const esp_err_t txPowerResult = esp_wifi_set_max_tx_power(40);
  UsbLog::printf("Config AP %s at http://192.168.4.1; BLE scan remains active; Wi-Fi TX power rc=%d.\n",
                Config::ConfigPortalSsid, static_cast<int>(txPowerResult));

  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html; charset=utf-8", kPage);
  });
  server.on("/api/login", HTTP_POST, handleLogin);
  server.on("/api/devices", HTTP_GET, handleDevices);
  server.on("/api/save", HTTP_POST, handleSave);
  server.on("/api/exit", HTTP_POST, handleExit);
  server.onNotFound([]() {
    server.send(404, "application/json; charset=utf-8", "{\"ok\":false}");
  });
  server.begin();
  active = true;
  return true;
}

void loop() {
  if (active) server.handleClient();
}

bool isActive() { return active; }

bool takeRestartRequest() {
  if (restartAt == 0U || static_cast<int32_t>(millis() - restartAt) < 0) return false;
  restartAt = 0;
  return true;
}

void setBleScanning(bool scanning) { bleScanning = scanning; }

void publishAntDevice(const std::string &name,
                      const std::string &address,
                      uint8_t addressType,
                      int rssi) {
  if (!active || !BmsTarget::isAntName(name) || address.size() != 17U) return;
  const uint32_t now = millis();
  portENTER_CRITICAL(&devicesMux);

  size_t index = deviceCount;
  for (size_t i = 0; i < deviceCount; ++i) {
    if (BmsTarget::macEqual(address, devices[i].address)) {
      index = i;
      break;
    }
  }
  if (index == deviceCount) {
    if (deviceCount < kDeviceCapacity) {
      ++deviceCount;
    } else {
      index = nextReplacement;
      nextReplacement = (nextReplacement + 1U) % kDeviceCapacity;
    }
  }
  if (devices[index].address[0] != '\0' &&
      static_cast<uint32_t>(now - devices[index].seenAt) < 500U) {
    devices[index].rssi = static_cast<int16_t>(rssi);
    portEXIT_CRITICAL(&devicesMux);
    return;
  }
  snprintf(devices[index].name, sizeof(devices[index].name), "%s", name.c_str());
  snprintf(devices[index].address, sizeof(devices[index].address), "%s", address.c_str());
  devices[index].addressType = addressType;
  devices[index].rssi = static_cast<int16_t>(rssi);
  devices[index].seenAt = now;
  portEXIT_CRITICAL(&devicesMux);
}

}  // namespace ConfigPortal
