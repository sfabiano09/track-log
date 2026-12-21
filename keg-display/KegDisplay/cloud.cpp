#include "cloud.h"
#include "config.h"
#include "secrets.h"
#include "store.h"
#include "board.h"
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

static WiFiMulti wifi;
static String idToken; static uint32_t tokenAtMs = 0;
static volatile bool wifiOk = false, timeStarted = false, wantUpload = false;
static String statusText = "Starting", lastId, lastErr;
static SemaphoreHandle_t mtx;   // guards statusText and lastId (Strings must not be copied inside a critical section)
static char tzNow[40] = TZ_E;

static void setStatus(const String& s) { xSemaphoreTake(mtx, portMAX_DELAY); statusText = s; xSemaphoreGive(mtx); }
String Cloud::status() { xSemaphoreTake(mtx, portMAX_DELAY); String s = statusText; xSemaphoreGive(mtx); return s; }
String Cloud::lastError() { xSemaphoreTake(mtx, portMAX_DELAY); String s = lastErr; xSemaphoreGive(mtx); return s; }
String Cloud::lastUploadedId() { xSemaphoreTake(mtx, portMAX_DELAY); String s = lastId; xSemaphoreGive(mtx); return s; }
bool Cloud::wifiUp() { return wifiOk; }
void Cloud::requestUpload() { wantUpload = true; }
bool Cloud::uploadRequested() { return wantUpload; }
bool Cloud::clockSet() { return time(nullptr) > 1700000000; }

void Cloud::setTimeZone(const char* tz) {
  strncpy(tzNow, tz, sizeof tzNow - 1);
  setenv("TZ", tzNow, 1); tzset();
}

// POST JSON, return HTTP code and body. Note: certificate checking is off (setInsecure) to keep setup simple.
static int post(const String& url, const String& body, String& resp, const String& bearer = "") {
  WiFiClientSecure c; c.setInsecure();
  HTTPClient h; h.setTimeout(15000);
  if (!h.begin(c, url)) return -1;
  h.addHeader("Content-Type", "application/json");
  if (bearer.length()) h.addHeader("Authorization", "Bearer " + bearer);
  int code = h.POST(body); resp = h.getString(); h.end();
  return code;
}

// Remembers why the last sign-in or upload failed: the HTTP code and Firebase's own message.
static void noteError(const char* what, int code, const String& resp) {
  String msg;
  if (code < 0) msg = HTTPClient::errorToString(code) + " (heap " + String(ESP.getFreeHeap() / 1024) + " KB)";
  else { JsonDocument e; if (!deserializeJson(e, resp)) msg = e["error"]["message"].as<String>(); if (msg.isEmpty() || msg == "null") msg = resp.substring(0, 80); }
  String s = String(what) + " " + String(code) + ": " + msg;
  xSemaphoreTake(mtx, portMAX_DELAY); lastErr = s; xSemaphoreGive(mtx);
}

// Signs in as the display's own Firebase user. Tokens last an hour; renew after 50 minutes.
static bool ensureLogin() {
  if (idToken.length() && millis() - tokenAtMs < 50UL * 60 * 1000) return true;
  JsonDocument req; req["email"] = FB_EMAIL; req["password"] = FB_PASSWORD; req["returnSecureToken"] = true;
  String body, resp; serializeJson(req, body);
  int code = post(String("https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=") + FB_API_KEY, body, resp);
  if (code != 200) { idToken = ""; noteError("Sign-in", code, resp); setStatus((code == 400 ? "Login failed " : "Sign-in error ") + String(code)); return false; }
  JsonDocument r; deserializeJson(r, resp);
  idToken = r["idToken"].as<String>(); tokenAtMs = millis();
  return idToken.length() > 0;
}

// Turns one saved pull into a Firestore write at events/{race id}/keg/{pull id}.
static bool upload(const String& json, String& idOut) {
  JsonDocument p; if (deserializeJson(p, json)) return true;   // unreadable file: drop it from the queue
  idOut = p["id"].as<String>();
  String name = String("projects/") + FB_PROJECT + "/databases/(default)/documents/events/" + p["eid"].as<String>() + "/keg/" + idOut;

  JsonDocument w; JsonObject wr = w["writes"].add<JsonObject>();
  JsonObject upd = wr["update"].to<JsonObject>(); upd["name"] = name;
  JsonObject f = upd["fields"].to<JsonObject>();
  for (JsonPair kv : p.as<JsonObject>()) {
    const char* k = kv.key().c_str();
    if (!strcmp(k, "ms") || !strcmp(k, "boot") || !strcmp(k, "clock")) continue;   // display-only bookkeeping
    JsonVariant v = kv.value();
    if (v.is<JsonArray>()) {
      JsonArray vals = f[k]["arrayValue"]["values"].to<JsonArray>();
      for (JsonVariant x : v.as<JsonArray>()) vals.add<JsonObject>()["integerValue"] = String(x.as<long>());
    } else if (v.is<bool>()) f[k]["booleanValue"] = v.as<bool>();
    else if (v.is<long>()) f[k]["integerValue"] = String(v.as<long>());
    else if (v.is<float>()) f[k]["doubleValue"] = v.as<double>();
    else f[k]["stringValue"] = v.as<String>();
  }
  JsonObject t = wr["updateTransforms"].add<JsonObject>();
  t["fieldPath"] = "updatedAt"; t["setToServerValue"] = "REQUEST_TIME";

  String body, resp; serializeJson(w, body);
  int code = post(String("https://firestore.googleapis.com/v1/projects/") + FB_PROJECT + "/databases/(default)/documents:commit", body, resp, idToken);
  if (code == 200) return true;
  if (code == 401 || code == 403) idToken = "";                // sign in again next time
  noteError("Upload", code, resp);
  setStatus(code == 403 ? "Upload refused" : "Upload error " + String(code));
  return false;
}

static void task(void*) {
  for (int i = 0; i < NUM_WIFI; i++) wifi.addAP(WIFI_NETS[i].ssid, WIFI_NETS[i].pass);
  for (;;) {
    wifiOk = wifi.run(5000) == WL_CONNECTED;
    if (!wifiOk) { setStatus("No Wi-Fi"); vTaskDelay(pdMS_TO_TICKS(5000)); continue; }
    if (!timeStarted) { configTzTime(tzNow, "pool.ntp.org", "time.google.com"); timeStarted = true; }
    if (!Cloud::clockSet()) { setStatus("Setting clock"); vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
    Store::fixClock();

    String path, json, id;
    if (!wantUpload) {                                            // uploads only when asked
      int n = Store::pendingCount();
      setStatus(n ? String(n) + " to upload" : "Nothing to upload");
      vTaskDelay(pdMS_TO_TICKS(1000)); continue;
    }
    if (!Store::nextPending(path, json)) {
      wantUpload = false;
      setStatus(Store::noClockCount() ? "Some pulls have no time" : "All uploaded");
      vTaskDelay(pdMS_TO_TICKS(2000)); continue;
    }
    if (!ensureLogin()) { vTaskDelay(pdMS_TO_TICKS(10000)); continue; }
    setStatus("Uploading");
    bool up = upload(json, id);
    Board::resyncScreen();                                       // the secure connection is a big Wi-Fi burst
    if (up) {
      Store::markUploaded(path);
      xSemaphoreTake(mtx, portMAX_DELAY); lastId = id; xSemaphoreGive(mtx);
      setStatus("Uploaded");
      vTaskDelay(pdMS_TO_TICKS(200));
    } else vTaskDelay(pdMS_TO_TICKS(5000));
  }
}

void Cloud::begin() {
  mtx = xSemaphoreCreateMutex();
  WiFi.mode(WIFI_STA);
  xTaskCreatePinnedToCore(task, "cloud", 12288, nullptr, 1, nullptr, 0);
}
