#include "WebConsole.h"

#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "WebPage.h"
#include "AppState.h"
#include "AudioPipeline.h"
#include "BtAudio.h"
#include "CommandRouter.h"

namespace {
WebServer server(WEB_PORT);
}

extern AudioPipeline g_audio;

void WebConsole::begin() {
  uint16_t chipId = (uint16_t)(ESP.getEfuseMac() & 0xFFFF);
  char ssid[40];
  snprintf(ssid, sizeof(ssid), "%s-%04X", WIFI_AP_PREFIX, chipId);

  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, WIFI_AP_PASSWORD);
  delay(100);

  IPAddress ip = WiFi.softAPIP();
  Serial.printf("[网络] 热点: %s  密码: %s\n", ssid, WIFI_AP_PASSWORD);
  Serial.printf("[网络] 打开 http://%s/ 或 http://%s.local/\n", ip.toString().c_str(), MDNS_HOST);

  if (MDNS.begin(MDNS_HOST)) {
    MDNS.addService("http", "tcp", WEB_PORT);
  } else {
    Serial.println("[网络] mDNS 启动失败，只能用 IP 访问");
  }

  server.on("/", []() {
    server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
  });

  server.on("/api/status", []() {
    JsonDocument doc;
    char title[96], artist[96], peer[48];
    stateLock();
    doc["conn"] = g_state.btConnected;
    doc["playing"] = g_state.audioPlaying;
    doc["vol"] = g_state.volume;
    doc["eq"] = g_state.eqEnabled;
    doc["low"] = g_state.eqLowDb;
    doc["mid"] = g_state.eqMidDb;
    doc["high"] = g_state.eqHighDb;
    doc["led"] = g_state.ledMode;
    doc["sr"] = g_state.sampleRate;
    doc["uptime"] = g_state.uptimeSec;
    doc["drop"] = g_state.dropBytes;
    strncpy(title, g_state.title, sizeof(title) - 1); title[sizeof(title) - 1] = 0;
    strncpy(artist, g_state.artist, sizeof(artist) - 1); artist[sizeof(artist) - 1] = 0;
    strncpy(peer, g_state.peerName, sizeof(peer) - 1); peer[sizeof(peer) - 1] = 0;
    stateUnlock();

    doc["title"] = title;
    doc["artist"] = artist;
    doc["peer"] = peer;
    doc["heap"] = ESP.getFreeHeap();
    doc["ip"] = WiFi.softAPIP().toString();

    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
  });

  server.on("/api/spectrum", []() {
    uint8_t bands[SPECTRUM_BANDS];
    spectrumCopy(bands);

    JsonDocument doc;
    JsonArray arr = doc["bands"].to<JsonArray>();
    for (int i = 0; i < SPECTRUM_BANDS; ++i) arr.add(bands[i]);
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
  });

  server.on("/api/volume", []() {
    if (!server.hasArg("value")) {
      server.send(400, "application/json", "{\"ok\":false}");
      return;
    }
    int v = server.arg("value").toInt();
    if (v < 0) v = 0;
    if (v > VOLUME_MAX) v = VOLUME_MAX;

    stateLock();
    g_state.volume = (uint8_t)v;
    stateUnlock();
    g_audio.setVolume((uint8_t)v);

    server.send(200, "application/json", String("{\"ok\":true,\"vol\":") + v + "}");
  });

  server.on("/api/eq", []() {
    String reply;
    String cmd = String("EQ=") + server.arg("low") + "," + server.arg("mid") + "," + server.arg("high");
    handleCommand(cmd, &reply);

    if (server.hasArg("enabled")) {
      handleCommand(String("EQON=") + (server.arg("enabled").toInt() ? "1" : "0"), &reply);
    }
    server.send(200, "application/json",
                String("{\"ok\":true,\"detail\":\"") + reply + "\"}");
  });

  server.on("/api/led", []() {
    String reply;
    handleCommand(String("LED=") + server.arg("mode"), &reply);
    server.send(200, "application/json", String("{\"ok\":true,\"detail\":\"") + reply + "\"}");
  });

  server.on("/api/player", []() {
    String reply;
    handleCommand(server.arg("cmd"), &reply);
    server.send(200, "application/json", String("{\"ok\":true,\"detail\":\"") + reply + "\"}");
  });

  server.onNotFound([]() {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"not found\"}");
  });

  server.begin();
  Serial.println("[网络] Web 控制台已启动");
}

void WebConsole::loop() { server.handleClient(); }
