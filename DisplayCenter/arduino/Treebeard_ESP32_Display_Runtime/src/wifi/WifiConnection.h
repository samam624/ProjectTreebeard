// Joining the home network at start-up, falling back to the receiver's own hotspot, and getting back on after an outage.
#pragma once

void scheduleCloudCatchUpAfterWifiRecovery(uint32_t now)
{
  // Do not wait for the old periodic deadlines after an outage. Upload the latest
  // sensor snapshot immediately, then stagger the less urgent pulls so reconnecting
  // does not launch every TLS handshake in one burst.
  if (strlen(TREEBEARD_CLOUD_BOOTSTRAP_URL) > 0 && (cloudUploadUrl[0] == '\0' || cloudApiToken[0] == '\0'))
  {
    nextCloudBootstrapMs = now;
  }
  if (cloudEnabled)
  {
    const uint32_t earliestUploadMs = cloudLastAttemptMs == 0
        ? now
        : cloudLastAttemptMs + CLOUD_MIN_UPLOAD_SPACING_MS;
    nextCloudSyncMs = (int32_t)(now - earliestUploadMs) >= 0 ? now : earliestUploadMs;
    nextCloudDisplaySyncMs = now + 1000UL;
    nextCloudConfigPullMs = now + 2000UL;
    nextCloudAutoCalPullMs = now + 3000UL;
  }
}

uint32_t wifiReconnectDelayMs(uint32_t attempt)
{
  // 5s, 10s, 20s, 40s, then one attempt per minute until the AP returns.
  uint8_t shift = attempt > 4 ? 4 : (attempt == 0 ? 0 : (uint8_t)attempt - 1);
  uint32_t delayMs = WIFI_RECONNECT_MIN_DELAY_MS << shift;
  return delayMs > WIFI_RECONNECT_MAX_DELAY_MS ? WIFI_RECONNECT_MAX_DELAY_MS : delayMs;
}

void maintainWifiConnection(uint32_t now)
{
#if TREEBEARD_ENABLE_WIFI
  if (!wifiStationDesired || wifiSetupPortalActive || wifiLocalOnly || activeWifiSsid[0] == '\0')
  {
    return;
  }
  if ((int32_t)(now - wifiLastHealthCheckMs) < (int32_t)WIFI_HEALTH_CHECK_INTERVAL_MS)
  {
    return;
  }
  wifiLastHealthCheckMs = now;

  if (hasUsableStationConnection())
  {
    if (!wifiStationConnected || wifiDisconnectedSinceMs != 0)
    {
      wifiStationConnected = true;
      wifiLastConnectedMs = now;
      wifiDisconnectedSinceMs = 0;
      wifiReconnectAttempts = 0;
      nextWifiReconnectMs = 0;
      Serial.print("[Treebeard wifi] connection restored: ");
      Serial.println(WiFi.localIP());
      if (serverPtr != nullptr)
      {
        // Rebind the local app listener too; a full radio reset invalidates any
        // sockets that were open on the old station interface.
        server.begin();
      }
      scheduleCloudCatchUpAfterWifiRecovery(now);
      displayDirty = true;
      sensorDataDirty = true;
    }
    return;
  }

  wifiStationConnected = false;
  if (wifiDisconnectedSinceMs == 0)
  {
    wifiDisconnectedSinceMs = now;
    wifiDisconnectCount++;
    nextWifiReconnectMs = now;
    Serial.print("[Treebeard wifi] connection lost; status=");
    Serial.println((int)WiFi.status());
    displayDirty = true;
  }
  if ((int32_t)(now - nextWifiReconnectMs) < 0)
  {
    return;
  }

  wifiReconnectAttempts++;
  wifiReconnectAttemptTotal++;
  wifiLastReconnectAttemptMs = now;
  const bool resetRadio = wifiReconnectAttempts % WIFI_RECONNECT_RADIO_RESET_EVERY == 0;
  Serial.print("[Treebeard wifi] reconnect attempt ");
  Serial.print(wifiReconnectAttempts);
  Serial.println(resetRadio ? " (radio reset)" : "");

  if (resetRadio)
  {
    // A normal reconnect is enough for router/channel interruptions. Periodically
    // rebuild the station radio as well so a wedged DHCP/driver state cannot leave
    // the receiver offline forever.
    // Deliberately no WiFi.setSleep(false) here (or in the station connect below).
    // It was added on 2026-08-13 to make reconnects feel snappier and instead starved
    // the BLE scan task of radio airtime: BLE and WiFi share one antenna on the ESP32,
    // and the coexistence arbiter hands BLE its slices out of WiFi's modem-sleep
    // windows. Disabling that sleep produced exactly "good RSSI, huge miss%" on live
    // probes - fixed 2026-08-14, confirmed on hardware. Leave modem sleep at its
    // default (on) unless a *measured* reconnect-latency problem justifies revisiting
    // this, and if so, re-test BLE loss% on real probes before shipping it.
    WiFi.disconnect(true);
    delay(50);
    WiFi.mode(WIFI_STA);
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.begin(activeWifiSsid, activeWifiPassword);
  }
  else if (!WiFi.reconnect())
  {
    WiFi.begin(activeWifiSsid, activeWifiPassword);
  }

  nextWifiReconnectMs = now + wifiReconnectDelayMs(wifiReconnectAttempts);
#endif
}

// See wifiPortalRetryingSavedNetwork. Called from loop(); checks the station once a second.
void serviceSavedWifiRetryFromPortal(uint32_t now)
{
#if TREEBEARD_ENABLE_WIFI
  if (!wifiPortalRetryingSavedNetwork || !wifiSetupPortalActive || pendingRestartMs != 0)
  {
    return;
  }
  if (now - wifiPortalRetryLastCheckMs < 1000)
  {
    return;
  }
  wifiPortalRetryLastCheckMs = now;

  if (hasUsableStationConnection())
  {
    Serial.print("[Treebeard wifi] saved network back after ");
    Serial.print(wifiPortalRetryAttempts);
    Serial.print(" retries; leaving setup mode: ");
    Serial.println(WiFi.localIP());
    wifiPortalRetryingSavedNetwork = false;
    wifiPortalRetryRunning = false;
    wifiSetupPortalActive = false;
    markWifiCredentialsProven();
    wifiSetupScreenDrawn = false;
    wifiStationDesired = true;
    wifiLastConnectedMs = now;
    wifiLastHealthCheckMs = now;
    wifiDisconnectedSinceMs = 0;
    wifiReconnectAttempts = 0;
    nextWifiReconnectMs = 0;
    wifiStationConnected = true;
    clearWifiRetryState();
    if (dnsServerPtr != nullptr)
    {
      dnsServer.stop();
    }
    WiFi.softAPdisconnect(true);  // back to WIFI_STA; the station link stays up
    WiFi.setAutoReconnect(true);
    server.begin();
    scheduleCloudCatchUpAfterWifiRecovery(now);
    displayDirty = true;
    sensorDataDirty = true;
    return;
  }

  if (wifiPortalRetryRunning && now - wifiPortalRetryLastAttemptMs >= WIFI_PORTAL_RETRY_ATTEMPT_MS)
  {
    wifiPortalRetryRunning = false;
    WiFi.disconnect();  // station only; the hotspot stays up
  }

  if (now - wifiPortalRetryLastAttemptMs < WIFI_PORTAL_RETRY_INTERVAL_MS)
  {
    return;
  }
  wifiPortalRetryLastAttemptMs = now;
  // A join scans every channel, which interrupts the hotspot: never while someone is using the page.
  if (WiFi.softAPgetStationNum() > 0 && setupPageLastSeenMs != 0 && now - setupPageLastSeenMs < WIFI_PORTAL_PAGE_OPEN_MS)
  {
    return;
  }
  wifiPortalRetryAttempts++;
  Serial.print("[Treebeard wifi] retrying saved network from setup mode, attempt ");
  Serial.println(wifiPortalRetryAttempts);
  wifiPortalRetryRunning = true;
  WiFi.begin(activeWifiSsid, activeWifiPassword);
#endif
}

void setupWifi()
{
#if TREEBEARD_ENABLE_WIFI
  wifiStationConnected = false;
  wifiStationDesired = false;
  wifiSetupPortalActive = false;
  activeWifiSsid[0] = '\0';
  activeWifiPassword[0] = '\0';
  loadStoredWifiConfig();

  const bool forceSetupUnlocked = TREEBEARD_FORCE_WIFI_SETUP != 0 && LittleFS.exists(FORCE_WIFI_SETUP_UNLOCK_PATH);
  const bool forceSetupMode = TREEBEARD_FORCE_WIFI_SETUP != 0 && !forceSetupUnlocked;
  const bool useLocalOnly = wifiLocalOnly && !forceSetupMode;
  const char* stationSsid = (forceSetupMode || useLocalOnly) ? "" : (storedWifiLoaded ? configuredWifiSsid : WIFI_SSID);
  const char* stationPassword = (forceSetupMode || useLocalOnly) ? "" : (storedWifiLoaded ? configuredWifiPassword : WIFI_PASSWORD);

  if (forceSetupMode)
  {
    Serial.println("[Treebeard wifi] forced setup mode; no saved phone setup choice found");
  }
  else if (useLocalOnly)
  {
    Serial.println("[Treebeard wifi] local-only mode enabled; starting receiver access point");
  }
  else if (forceSetupUnlocked)
  {
    Serial.println("[Treebeard wifi] forced setup completed; using saved phone setup choice");
  }

  if (strlen(stationSsid) > 0)
  {
    wifiStationDesired = true;
    strlcpy(activeWifiSsid, stationSsid, sizeof(activeWifiSsid));
    strlcpy(activeWifiPassword, stationPassword, sizeof(activeWifiPassword));
    bootLog("connecting WiFi STA");
    Serial.print("[Treebeard wifi] SSID: ");
    Serial.println(stationSsid);
    Serial.print("[Treebeard wifi] credential source: ");
    Serial.println(storedWifiLoaded ? "LittleFS" : "firmware");
    renderWifiConnectingScreen(stationSsid, storedWifiLoaded ? "saved from phone app" : "firmware default");

    // No WiFi.setSleep(false) here - see the matching comment in the radio-reset
    // branch of maintainWifiConnection() for why that starves BLE reception.
    wifiLastDisconnectReason = 0;
    WiFi.onEvent(
        [](arduino_event_id_t, arduino_event_info_t info) {
          const uint8_t reason = info.wifi_sta_disconnected.reason;
          // Not our own disconnect(), which auto-reconnect also calls between its attempts.
          if (reason != WIFI_REASON_ASSOC_LEAVE && reason != WIFI_REASON_STA_LEAVING) wifiLastDisconnectReason = reason;
        },
        ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(activeWifiSsid, activeWifiPassword);

    uint32_t startMs = millis();
    while (!hasUsableStationConnection() && millis() - startMs < 15000)
    {
      delay(250);
      Serial.print(".");
    }
    Serial.println();

    if (hasUsableStationConnection())
    {
      wifiStationConnected = true;
      wifiLastConnectedMs = millis();
      clearWifiRetryState();
      markWifiCredentialsProven();
      Serial.print("[Treebeard wifi] connected: ");
      Serial.println(WiFi.localIP());
      return;
    }

    Serial.print("[Treebeard wifi] station connect failed; falling back to AP; reason ");
    Serial.println(wifiLastDisconnectReason);
    describeWifiJoinProblem(stationSsid);
    if (storedWifiLoaded)
    {
      uint8_t retryCount = loadWifiRetryCount();
      if (!wifiCredentialsUnproven && retryCount < WIFI_CONNECT_REBOOT_RETRIES)
      {
        retryCount++;
        saveWifiRetryCount(retryCount);
        Serial.print("[Treebeard wifi] saved credential retry reboot ");
        Serial.print(retryCount);
        Serial.print("/");
        Serial.println(WIFI_CONNECT_REBOOT_RETRIES);
        renderWifiRetryScreen(stationSsid, retryCount, WIFI_CONNECT_REBOOT_RETRIES);
        Serial.flush();
        delay(1500);
        intentionalRestartPending = true;
        ESP.restart();
      }
      clearWifiRetryState();
      Serial.println(wifiCredentialsUnproven ? "[Treebeard wifi] new credentials did not join; setup AP + retrying saved network"
                                             : "[Treebeard wifi] saved credential retries exhausted; setup AP + retrying saved network");
      wifiPortalRetryingSavedNetwork = true;
      wifiPortalRetryLastAttemptMs = millis();
    }
    wifiSetupPortalActive = true;
    wifiStationDesired = false;
    renderWifiSetupScreen(wifiCredentialsUnproven ? wifiJoinProblem
                          : wifiPortalRetryingSavedNetwork ? "Home WiFi not reachable - still logging, retrying each minute"
                                                         : "Could not join home WiFi");
    WiFi.setAutoReconnect(false);  // serviceSavedWifiRetryFromPortal() paces the retries instead
    WiFi.disconnect(true);
    delay(250);
  }
  else if (useLocalOnly)
  {
    clearWifiRetryState();
    wifiSetupScreenDrawn = false;
  }
  else
  {
    wifiSetupPortalActive = true;
    renderWifiSetupScreen("First-time setup needed");
  }

  bootLog("starting WiFi AP");
  WiFi.persistent(false);
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  delay(100);
  // AP+station while retrying the saved network. setSleep(false) only for a pure AP: with BLE
  // running (retry mode) it would starve BLE of airtime (see maintainWifiConnection()).
  WiFi.mode(wifiPortalRetryingSavedNetwork ? WIFI_AP_STA : WIFI_AP);
  if (!wifiPortalRetryingSavedNetwork) WiFi.setSleep(false);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  bool apStarted = AP_PASSWORD[0] == '\0' ? WiFi.softAP(AP_SSID) : WiFi.softAP(AP_SSID, AP_PASSWORD);
  if (!apStarted)
  {
    Serial.println("[Treebeard wifi] AP start failed; retrying radio reset");
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(250);
    WiFi.mode(wifiPortalRetryingSavedNetwork ? WIFI_AP_STA : WIFI_AP);
    if (!wifiPortalRetryingSavedNetwork) WiFi.setSleep(false);
    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
    apStarted = AP_PASSWORD[0] == '\0' ? WiFi.softAP(AP_SSID) : WiFi.softAP(AP_SSID, AP_PASSWORD);
  }
  if (!apStarted)
  {
    bootLog("WiFi AP start failed");
  }
  else
  {
    Serial.print("[Treebeard wifi] AP SSID: ");
    Serial.println(AP_SSID);
    Serial.print("[Treebeard wifi] AP IP: ");
    Serial.println(WiFi.softAPIP());
    if (dnsServerPtr == nullptr)
    {
      dnsServerPtr = new DNSServer();
    }
    if (dnsServerPtr != nullptr)
    {
      dnsServer.start(53, "*", WiFi.softAPIP());
      Serial.println("[Treebeard wifi] captive DNS started");
    }
  }
#endif
}
