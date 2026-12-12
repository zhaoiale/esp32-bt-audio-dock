#include "CommandRouter.h"
#include <math.h>
#include <stdio.h>
#include "AppState.h"
#include "AudioPipeline.h"
#include "BtAudio.h"

extern AudioPipeline g_audio;

static void replySet(String* reply, const String& text) {
  if (reply != nullptr) *reply = text;
}

static String stateSummary() {
  char buf[256];
  stateLock();
  snprintf(buf, sizeof(buf),
           "conn=%d playing=%d vol=%u eq=%d(%d,%d,%d) led=%u sr=%u peer=%s",
           g_state.btConnected ? 1 : 0, g_state.audioPlaying ? 1 : 0,
           (unsigned)g_state.volume, g_state.eqEnabled ? 1 : 0, (int)g_state.eqLowDb,
           (int)g_state.eqMidDb, (int)g_state.eqHighDb, (unsigned)g_state.ledMode,
           (unsigned)g_state.sampleRate, g_state.peerName);
  stateUnlock();
  return String(buf);
}

void handleCommand(const String& line, String* reply) {
  String cmd = line;
  cmd.trim();
  if (cmd.isEmpty()) return;

  // 允许 "VOL 60" 和 "VOL=60" 两种写法
  cmd.replace(" ", "=");
  int eqPos = cmd.indexOf('=');
  String key = (eqPos >= 0) ? cmd.substring(0, eqPos) : cmd;
  String value = (eqPos >= 0) ? cmd.substring(eqPos + 1) : "";
  key.toUpperCase();

  if (key == "VOL") {
    int v = value.toInt();
    if (v < 0) v = 0;
    if (v > VOLUME_MAX) v = VOLUME_MAX;
    stateLock();
    g_state.volume = (uint8_t)v;
    stateUnlock();
    g_audio.setVolume((uint8_t)v);
    replySet(reply, "OK VOL=" + String(v));
    return;
  }

  if (key == "EQ") {
    int a = 0, b = 0, c = 0;
    if (sscanf(value.c_str(), "%d,%d,%d", &a, &b, &c) != 3) {
      replySet(reply, "ERR 格式应为 EQ=低,中,高");
      return;
    }
    if (a > EQ_MAX_DB) a = EQ_MAX_DB; if (a < -EQ_MAX_DB) a = -EQ_MAX_DB;
    if (b > EQ_MAX_DB) b = EQ_MAX_DB; if (b < -EQ_MAX_DB) b = -EQ_MAX_DB;
    if (c > EQ_MAX_DB) c = EQ_MAX_DB; if (c < -EQ_MAX_DB) c = -EQ_MAX_DB;

    stateLock();
    g_state.eqLowDb = (int8_t)a;
    g_state.eqMidDb = (int8_t)b;
    g_state.eqHighDb = (int8_t)c;
    stateUnlock();
    g_audio.setEqGains((int8_t)a, (int8_t)b, (int8_t)c);
    replySet(reply, "OK EQ=" + String(a) + "," + String(b) + "," + String(c));
    return;
  }

  if (key == "EQON") {
    bool on = value.toInt() != 0;
    stateLock();
    g_state.eqEnabled = on;
    stateUnlock();
    g_audio.setEqEnabled(on);
    replySet(reply, String("OK EQON=") + (on ? "1" : "0"));
    return;
  }

  if (key == "LED") {
    int m = value.toInt();
    if (m < 0) m = 0;
    if (m > 2) m = 2;
    stateLock();
    g_state.ledMode = (uint8_t)m;
    stateUnlock();
    replySet(reply, "OK LED=" + String(m));
    return;
  }

  if (key == "PLAY" || key == "PAUSE" || key == "STOP" || key == "NEXT" || key == "PREV") {
    String lower = key;
    lower.toLowerCase();
    g_bt.playerCommand(lower.c_str());
    replySet(reply, "OK " + key);
    return;
  }

  if (key == "STATUS") {
    replySet(reply, stateSummary());
    return;
  }

  if (key == "HELP") {
    replySet(reply,
             "可用命令:\n"
             "  VOL=0-100            设置音量\n"
             "  EQ=低,中,高         三段增益，单位 dB，范围 -12~12\n"
             "  EQON=0/1             均衡器开关\n"
             "  LED=0/1/2            灯效：关/频谱/VU\n"
             "  PLAY|PAUSE|STOP|NEXT|PREV  控制手机播放\n"
             "  STATUS               查看当前状态");
    return;
  }

  replySet(reply, "ERR 未知命令: " + key);
}
