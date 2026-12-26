// The receiver's own web server: the phone page, Wi-Fi setup and every address it answers. Changes to settings are only
// accepted for a while after a restart.
#pragma once

// Local admin API (POST/DELETE on /ui, /cloud, /wifi) is only trusted for a grace window after
// boot. Anyone on the LAN can otherwise reach these handlers indefinitely -- including in
// local-only mode, where the device never leaves its own open AP. Power-cycling the device
// reopens the window, matching how other consumer IoT devices gate local admin access to
// "physically present shortly after a (re)boot" rather than "on my network, ever."
const unsigned long ADMIN_GRACE_WINDOW_MS = 15UL * 60UL * 1000UL;
// 64-bit milliseconds since boot (esp_timer), not millis(). 2026-12-11 review: the signed 32-bit
// (now - deadline) test below wrapped 2^31 ms (24.9 days) after the window closed, so a receiver up
// for 25+ days silently reopened admin access until the next wrap. A 64-bit clock never wraps.
int64_t adminUnlockUntilMs = 0;

static int64_t adminClockMs()
{
  return esp_timer_get_time() / 1000;
}

// Sliding expiry: an already-valid window gets extended by each successful admin
// action, so an in-progress editing session (e.g. tuning several plant cards in one
// sitting) doesn't get disruptively cut off mid-session. This doesn't weaken the
// security property above - an already-expired window can't extend itself, so someone
// who missed the post-boot period still can never gain admin access without a reboot.
bool isAdminActionAllowed()
{
  // A plain comparison on the 64-bit clock: it cannot wrap (see adminUnlockUntilMs), so neither the
  // millis() rollover at ~49.7 days nor the signed-difference wrap at ~24.9 days can reopen the window.
  const int64_t now = adminClockMs();
  if (now >= adminUnlockUntilMs)
  {
    return false;
  }
  adminUnlockUntilMs = now + (int64_t)ADMIN_GRACE_WINDOW_MS;
  return true;
}

// The phone page is sent from loop(), which also draws the panel, and send_P() returns only once
// the whole page is on the wire: 227 KB raw held the display 0.5 s on a good link and 5-10 s on a
// slow one, on every refresh (2026-12-16). Now: gzip (74 KB) when the browser takes it, and an
// ETag so a refresh revalidates with a 304 and no body. The compressed copy is generated
// (scripts/build_phone_page.py) and served only if it was made from this build's page source.
static String mobileAppEtag;
static bool mobileAppGzipFresh = false;

static uint32_t fnv1a32(const char* data, size_t len)
{
  uint32_t h = 0x811C9DC5UL;
  for (size_t i = 0; i < len; i++) h = (h ^ (uint8_t)data[i]) * 0x01000193UL;
  return h;
}

static void prepareMobileAppPage()
{
  const size_t len = strlen(TREEBEARD_MOBILE_APP_HTML);
  const uint32_t fnv = fnv1a32(TREEBEARD_MOBILE_APP_HTML, len);
  char tag[32];
  snprintf(tag, sizeof(tag), "\"tb-%08lx-%u\"", (unsigned long)fnv, (unsigned)len);
  mobileAppEtag = tag;
  mobileAppGzipFresh = fnv == TREEBEARD_MOBILE_APP_GZ_SOURCE_FNV && len == TREEBEARD_MOBILE_APP_GZ_SOURCE_LEN;
  Serial.printf("[Treebeard web] phone page %u bytes, gzip %s (%u bytes), etag %s\n", (unsigned)len,
                mobileAppGzipFresh ? "on" : "STALE - serving raw; run scripts/build_phone_page.py",
                (unsigned)TREEBEARD_MOBILE_APP_GZ_LEN, tag);
}

static void serveMobileApp(const char* path)
{
  Serial.printf("[Treebeard web] GET %s\n", path);
  server.sendHeader("Cache-Control", "no-cache");  // keep it, but ask every time
  server.sendHeader("ETag", mobileAppEtag);
  if (server.header("If-None-Match") == mobileAppEtag)
  {
    server.send(304);
    return;
  }
  if (mobileAppGzipFresh && server.header("Accept-Encoding").indexOf("gzip") >= 0)
  {
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/html", (PGM_P)TREEBEARD_MOBILE_APP_GZ, TREEBEARD_MOBILE_APP_GZ_LEN);
    return;
  }
  server.send_P(200, "text/html", TREEBEARD_MOBILE_APP_HTML);
}

void setupServer()
{
  prepareMobileAppPage();
  static const char* requestHeaders[] = {"If-None-Match", "Accept-Encoding"};
  server.collectHeaders(requestHeaders, 2);
  auto redirectToSetupApp = []() {
    server.sendHeader("Location", "http://192.168.4.1/app", true);
    server.sendHeader("Cache-Control", "no-store");
    server.send(302, "text/plain", "Open Treebeard setup at http://192.168.4.1/app\n");
  };

  server.on("/", HTTP_GET, []() { serveMobileApp("/"); });
  server.on("/app", HTTP_GET, []() { serveMobileApp("/app"); });

  server.on("/manifest.webmanifest", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /manifest.webmanifest");
    server.sendHeader("Cache-Control", "public, max-age=3600");
    server.send_P(200, "application/manifest+json", TREEBEARD_WEB_MANIFEST);
  });

  server.on("/sw.js", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /sw.js");
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "application/javascript", TREEBEARD_SERVICE_WORKER_JS);
  });

  server.on("/app-icon.svg", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /app-icon.svg");
    server.sendHeader("Cache-Control", "public, max-age=86400");
    server.send_P(200, "image/svg+xml", TREEBEARD_APP_ICON_SVG);
  });

  // ---- Bench instrument readout, http://<receiver>/bench ----
  //
  // Not reachable from the physical display by design; the panel shows plant data only. These
  // routes serve MSV3 bring-up probes, which the dashboard drops on purpose (see
  // MSV3_BENCH_MAGIC's comment) - so nothing here can put a bench reading into plant history.
  // The bench readout is the app's own Bench TAB, not a separate page - one implementation, so
  // the two cannot drift apart. This route survives only so an existing /bench bookmark still
  // lands somewhere useful.
  server.on("/bench", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /bench -> /app (Bench tab)");
    server.sendHeader("Location", "/app");
    server.send(302, "text/plain", "The bench readout is the Bench tab in the app.\n");
  });

  server.on("/bench-data", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", benchDataJson());
  });

  server.on("/bench-identify", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /bench-identify");
    StaticJsonDocument<128> body;
    if (deserializeJson(body, server.arg("plain")) != DeserializationError::Ok ||
        !body["sensorId"].is<int>())
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"sensorId required\"}");
      return;
    }
    const int sensorId = body["sensorId"].as<int>();
    if (sensorId < 0 || sensorId > 255)
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"sensorId out of range\"}");
      return;
    }
    // Addressed to one probe, never BENCH_CMD_TARGET_ALL. On a bench with several boards on air,
    // "blink whichever one hears me" is not an identification.
    if (!benchSendCommand((uint8_t)sensorId, BENCH_CMD_OP_IDENTIFY))
    {
      server.send(503, "application/json", "{\"ok\":false,\"error\":\"BLE advertiser unavailable\"}");
      return;
    }
    server.send(200, "application/json", "{\"ok\":true}");
  });

  // What the probes were last told, and a bench check of the LED path: POST {"sensorId":14,
  // "minutes":30} says WATER NOW for that sensor on the beacon only; minutes 0 ends it.
  server.on("/water-beacon", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", waterBeaconJson());
  });

  server.on("/water-beacon", HTTP_POST, []() {
    StaticJsonDocument<128> body;
    if (deserializeJson(body, server.arg("plain")) != DeserializationError::Ok ||
        !body["sensorId"].is<int>() || !body["minutes"].is<int>())
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"sensorId and minutes required\"}");
      return;
    }
    const int sensorId = body["sensorId"].as<int>();
    const int minutes = body["minutes"].as<int>();
    if (sensorId < 1 || sensorId > MAX_SENSOR_ID || minutes < 0 || minutes > 120)
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"sensorId 1-16, minutes 0-120\"}");
      return;
    }
    waterBeaconTestUntilMs = millis() + (uint32_t)minutes * 60000UL;
    waterBeaconTestSensor = minutes > 0 ? (uint8_t)sensorId : 0;
    server.send(200, "application/json", waterBeaconJson());
  });

  // 2026-12-11 TEMPORARY backlight test: the maintainer sees moving vertical lines at low
  // brightness. GET /backlight-test?hz=N retimes the backlight PWM (not saved; a reboot returns
  // to BACKLIGHT_PWM_FREQUENCY_HZ) so frequencies can be compared by eye. Q1's gate pull-up R8 is
  // 100 kohm, so Q1 turns off slowly and a high frequency compresses the dimming range: judge
  // brightness as well as the lines. The 10-bit backlight has its own LEDC timer (the buzzer is
  // 8-bit), so this cannot retime the buzzer.
  server.on("/backlight-probe", HTTP_GET, []() {
    const int pct = server.hasArg("pct") ? constrain((int)server.arg("pct").toInt(), 1, 100) : -1;
    server.send(200, "text/plain", probeBacklightPin(pct));
  });

  server.on("/backlight-test", HTTP_GET, []() {
    if (server.hasArg("cycle"))
    {
      // One tap from a phone: the receiver steps through BACKLIGHT_CYCLE_HZ itself and labels
      // each step on the screen, so the frequencies are compared by watching the panel only.
      // ?pct=N dims to N % for the cycle only (the saved brightness is untouched and restored).
      const int pct = server.hasArg("pct") ? constrain((int)server.arg("pct").toInt(), 1, 100) : -1;
      if (server.hasArg("suspects"))
      {
        startBacklightFrequencyCycle(millis(), pct >= 0 ? pct : 30, false, 0, true);
        String body = "suspect test at " + String(pct >= 0 ? pct : 30) + "%, " + String(BACKLIGHT_CYCLE_DWELL_MS / 1000) + " s each:\n";
        for (uint8_t i = 0; i < BACKLIGHT_SUSPECT_COUNT; i++) body += String(BACKLIGHT_SUSPECTS[i].label) + "\n";
        server.send(200, "text/plain", body);
        return;
      }
      if (server.hasArg("levels"))
      {
        const uint16_t levelHz = (uint16_t)constrain((int)(server.hasArg("hz") ? server.arg("hz").toInt() : (long)BACKLIGHT_PWM_FREQUENCY_HZ), 50, 39000);
        startBacklightFrequencyCycle(millis(), -1, true, levelHz, false);
        String body = "level sweep at " + String(levelHz) + " Hz, " + String(BACKLIGHT_CYCLE_DWELL_MS / 1000) + " s each:";
        for (uint8_t i = 0; i < BACKLIGHT_LEVEL_SWEEP_COUNT; i++) body += " " + String(BACKLIGHT_LEVEL_SWEEP[i]) + "%";
        server.send(200, "text/plain", body + "\nthen back to the saved brightness\n");
        return;
      }
      startBacklightFrequencyCycle(millis(), pct, false, 0, false);
      String body = "cycling backlight PWM, " + String(BACKLIGHT_CYCLE_DWELL_MS / 1000) + " s each:\n";
      for (uint8_t i = 0; i < BACKLIGHT_CYCLE_COUNT; i++)
      {
        body += String((char)('A' + i)) + "  " + BACKLIGHT_CYCLE_HZ[i] + " Hz\n";
      }
      body += "then back to " + String(BACKLIGHT_PWM_FREQUENCY_HZ) + " Hz\n";
      server.send(200, "text/plain", body);
      return;
    }
    const long hz = server.hasArg("hz") ? server.arg("hz").toInt() : 0;
    if (hz < 50 || hz > 39000)
    {
      server.send(400, "text/plain", "hz must be 50-39000\n");
      return;
    }
    const uint32_t actual = ledcChangeFrequency(TFT_BACKLIGHT, (uint32_t)hz, BACKLIGHT_PWM_RESOLUTION_BITS);
    applyBacklightFromSettings();
    Serial.printf("[Treebeard backlight] test frequency %ld Hz -> %lu Hz\n", hz, (unsigned long)actual);
    server.send(actual == 0 ? 500 : 200, "text/plain",
                String("backlight PWM ") + (unsigned long)actual + " Hz (requested " + hz + ", 0 = failed)\n");
  });

  server.on("/ping", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /ping");
    server.send(200, "text/plain", "pong\n");
  });

  server.on("/generate_204", HTTP_GET, redirectToSetupApp);
  server.on("/gen_204", HTTP_GET, redirectToSetupApp);
  server.on("/hotspot-detect.html", HTTP_GET, redirectToSetupApp);
  server.on("/library/test/success.html", HTTP_GET, redirectToSetupApp);
  server.on("/connecttest.txt", HTTP_GET, redirectToSetupApp);
  server.on("/ncsi.txt", HTTP_GET, redirectToSetupApp);

  server.on("/ui", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /ui");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", readUiJson());
  });

  server.on("/ui", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /ui");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    if (writeUiJson(server.arg("plain")))
    {
      server.send(200, "application/json", "{\"ok\":true}");
    }
  });

  server.on("/data", HTTP_GET, []() {
    setupPageLastSeenMs = max<uint32_t>(1, millis());
    Serial.println("[Treebeard web] GET /data");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", sensorDataJson());
    // Sampled here, not just in loop(): this is the deepest loopTask call path in the build
    // (handler frame + sensorDataJson()'s StaticJsonDocument<8192> + the returned String).
    recordLoopTaskStackFree();
  });

  server.on("/display", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /display");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", displaySettingsJson());
  });

  server.on("/display", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /display");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    writeDisplaySettingsJson(server.arg("plain"));
  });

  server.on("/sound", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /sound");
    server.sendHeader("Cache-Control", "no-store");
    DynamicJsonDocument doc(1536);
    doc["ok"] = true;
    doc["enabled"] = soundEnabled;
    uint64_t utcMs = 0;
    doc["clockKnown"] = localClockUtcMs(utcMs);
    doc["clockSource"] = localClockSource();
    if (utcMs != 0) doc["localMinute"] = quiet_hours::localMinuteOfDay(utcMs);
    doc["mutedNow"] = soundsMutedNow();
    doc["volume"] = soundVolumePercent;
    doc["startupSound"] = STARTUP_SOUNDS[startupSoundIndex].key;
    doc["waterSound"] = WATER_SOUNDS[waterSoundIndex].key;
    JsonArray startupOptions = doc.createNestedArray("startupOptions");
    for (uint8_t k = 0; k < STARTUP_SOUND_COUNT; k++)
    {
      JsonObject option = startupOptions.createNestedObject();
      option["key"] = STARTUP_SOUNDS[k].key;
      option["label"] = STARTUP_SOUNDS[k].label;
    }
    JsonArray waterOptions = doc.createNestedArray("waterOptions");
    for (uint8_t k = 0; k < WATER_SOUND_COUNT; k++)
    {
      JsonObject option = waterOptions.createNestedObject();
      option["key"] = WATER_SOUNDS[k].key;
      option["label"] = WATER_SOUNDS[k].label;
    }
    doc["ready"] = buzzerReady;
    doc["setupStep"] = buzzerSetupStep;
    doc["isrCount"] = buzzerSynth.isrCount;
    doc["lastPeakDutyQ4"] = buzzerSynth.lastDutyQ4;
    String output;
    serializeJson(doc, output);
    server.send(200, "application/json", output);
  });

  server.on("/sound", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /sound");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    // Any of: enabled (bool), volume (1-100), startupSound / waterSound (a key from GET's
    // options), play ("startup" | "water": play it now, even with alerts switched off - the user
    // asked to hear it - but not in quiet hours; the reply's "played" says which), test (true: same
    // as play "water", kept for older app pages).
    StaticJsonDocument<192> doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    const bool hasEnabled = !error && doc["enabled"].is<bool>();
    const bool hasVolume = !error && doc["volume"].is<int>() && doc["volume"].as<int>() >= 1 && doc["volume"].as<int>() <= 100;
    const int startup = error ? -1 : findBuzzerSound(STARTUP_SOUNDS, STARTUP_SOUND_COUNT, doc["startupSound"] | "");
    const int water = error ? -1 : findBuzzerSound(WATER_SOUNDS, WATER_SOUND_COUNT, doc["waterSound"] | "");
    const char* play = error ? "" : (const char*)(doc["play"] | ((doc["test"] | false) ? "water" : ""));
    const bool wantsPlay = strcmp(play, "startup") == 0 || strcmp(play, "water") == 0;
    if (!hasEnabled && !hasVolume && startup < 0 && water < 0 && !wantsPlay)
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"enabled, volume (1-100), startupSound, waterSound or play is required\"}");
      return;
    }
    if (startup >= 0) startupSoundIndex = (uint8_t)startup;
    if (water >= 0) waterSoundIndex = (uint8_t)water;
    if (hasVolume) soundVolumePercent = (uint8_t)doc["volume"].as<int>();
    if (hasEnabled) setSoundEnabledLocal(doc["enabled"].as<bool>()); // persists everything
    else if (hasVolume || startup >= 0 || water >= 0) persistSoundSettings();
    if (wantsPlay && buzzerReady)
    {
      const bool wasEnabled = soundEnabled;
      soundEnabled = true;
      if (strcmp(play, "startup") == 0) playStartupSound();
      else playWaterSound();
      soundEnabled = wasEnabled;
    }
    const bool silenced = wantsPlay && soundsMutedNow();
    server.send(200, "application/json", silenced ? "{\"ok\":true,\"played\":false}" : "{\"ok\":true}");
  });

  // The page sends the phone's time while it is open, for a receiver that has no cloud to ask. Cloud
  // time always wins (localClockUtcMs()).
  server.on("/clock", HTTP_POST, []() {
    StaticJsonDocument<96> body;
    const bool parsed = deserializeJson(body, server.arg("plain")) == DeserializationError::Ok;
    const uint64_t utcMs = parsed ? (body["utcMs"] | 0ULL) : 0ULL;
    if (utcMs < 1767225600000ULL || utcMs > 4102444800000ULL)  // 2026 to 2100
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"utcMs required\"}");
      return;
    }
    setLiveClock(utcMs, ClockSource::Phone);
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/orientation", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /orientation");
    server.sendHeader("Cache-Control", "no-store");
    StaticJsonDocument<64> doc;
    doc["ok"] = true;
    doc["flipped"] = displayFlipped;
    String output;
    serializeJson(doc, output);
    server.send(200, "application/json", output);
  });

  server.on("/orientation", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /orientation");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    StaticJsonDocument<64> doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));
    if (error || !doc["flipped"].is<bool>())
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"flipped (boolean) is required\"}");
      return;
    }
    // Reply first: the repaint is a full-screen write and the phone should not wait on it.
    const bool flipped = doc["flipped"].as<bool>();
    server.send(200, "application/json", flipped ? "{\"ok\":true,\"flipped\":true}" : "{\"ok\":true,\"flipped\":false}");
    setDisplayFlippedLocal(flipped);
  });

  server.on("/snapshot", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /snapshot");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", snapshotJson());
  });

  server.on("/device", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /device");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", deviceInfoJson());
  });

  server.on("/config-meta", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /config-meta");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", configMetaJson());
  });

  server.on("/claim", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /claim");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", claimInfoJson());
  });

  server.on("/cloud", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /cloud");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", cloudConfigJson());
  });

  server.on("/cloud", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /cloud");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    writeCloudConfigJson(server.arg("plain"));
  });

  // The only way to erase storage now (see mountLittleFsKeepingData()). Admin window plus an
  // explicit confirm, because it deletes queued history, Wi-Fi, cloud identity and all settings.
  server.on("/format-storage", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /format-storage");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    if (server.arg("confirm") != "erase-all")
    {
      server.send(400, "application/json", "{\"ok\":false,\"error\":\"pass confirm=erase-all; this erases ALL stored data\"}");
      return;
    }
    if (littleFsMountFailed)
    {
      LittleFS.end();
    }
    const bool formatted = LittleFS.format();
    server.send(formatted ? 200 : 500, "application/json",
                formatted ? "{\"ok\":true,\"restart\":true}" : "{\"ok\":false,\"error\":\"format failed\"}");
    if (formatted)
    {
      pendingRestartMs = millis() + 1000;
    }
  });

  server.on("/cloud", HTTP_DELETE, []() {
    Serial.println("[Treebeard web] DELETE /cloud");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    resetCloudConfig();
  });

  // Nudges the ~10-minute autocal poll cadence (runCloudAutoCalPull) to run again in
  // ~10s instead of waiting out the rest of the interval. Used by the local app right
  // after a successful calibration reset - resetSensorCalibration() in the phone page (setup_plants.js)
  // calls straight through to Supabase, bypassing this receiver entirely, so without this
  // the receiver has no way to know a reset just happened and the physical display/local
  // dashboard would keep showing the stale pre-reset range for up to ~10 minutes. No
  // sensor-specific targeting needed - the pull re-fetches every sensor's state in one
  // request regardless, so "refresh soon" is all this needs to communicate.
  server.on("/autocal-refresh", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /autocal-refresh");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    nextCloudAutoCalPullMs = 0;
    server.send(200, "application/json", "{\"ok\":true}");
  });

  server.on("/wifi", HTTP_GET, []() {
    Serial.println("[Treebeard web] GET /wifi");
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", wifiStatusJson());
  });

  server.on("/wifi", HTTP_POST, []() {
    Serial.println("[Treebeard web] POST /wifi");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    writeWifiConfigJson(server.arg("plain"));
  });

  server.on("/wifi", HTTP_DELETE, []() {
    Serial.println("[Treebeard web] DELETE /wifi");
    if (!isAdminActionAllowed())
    {
      server.send(401, "application/json", "{\"ok\":false,\"error\":\"admin session expired - power-cycle to reconfigure\"}");
      return;
    }
    forgetWifiConfig();
  });

  server.onNotFound([]() {
    Serial.print("[Treebeard web] 404 ");
    Serial.println(server.uri());
    if (!wifiStationConnected)
    {
      server.sendHeader("Location", "http://192.168.4.1/app", true);
      server.sendHeader("Cache-Control", "no-store");
      server.send(302, "text/plain", "Open Treebeard setup at http://192.168.4.1/app\n");
      return;
    }
    server.send(404, "text/plain", "not found\n");
  });

  server.begin();
}
