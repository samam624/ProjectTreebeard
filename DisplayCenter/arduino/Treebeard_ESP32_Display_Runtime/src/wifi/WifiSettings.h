// The home network this receiver was given (/wifi.json), whether it is on it, and the /wifi page of its web server.
#pragma once

const char AP_SSID[] = "Display-Center";
const char AP_PASSWORD[] = "";

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif

#ifndef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif

const uint8_t WIFI_CONNECT_REBOOT_RETRIES = 2;
const uint32_t WIFI_HEALTH_CHECK_INTERVAL_MS = 1000;
const uint32_t WIFI_RECONNECT_MIN_DELAY_MS = 5000;
const uint32_t WIFI_RECONNECT_MAX_DELAY_MS = 60000;
const uint8_t WIFI_RECONNECT_RADIO_RESET_EVERY = 5;

volatile bool wifiStationConnected = false;
volatile bool wifiStationDesired = false;
bool wifiLocalOnly = false;
bool wifiSetupPortalActive = false;
// 2026-12-11 review: a router that was down when the receiver booted sent it, after the two retry
// reboots, into the setup portal for good: BLE never started and nothing was collected until someone
// power-cycled it. Now, when SAVED credentials fail, the portal runs as an AP+station, BLE collects
// as usual, the saved network is retried every WIFI_PORTAL_RETRY_INTERVAL_MS (not while the setup page
// is open), and a successful join switches to normal mode in place - no reboot, so the
// readings queued meanwhile keep their ages (a reboot would reset them; see appendHistoryOutboxRowJson).
bool wifiPortalRetryingSavedNetwork = false;
const uint32_t WIFI_PORTAL_RETRY_INTERVAL_MS = 60000;
uint32_t wifiPortalRetryLastAttemptMs = 0;
uint32_t wifiPortalRetryLastCheckMs = 0;
uint32_t wifiPortalRetryAttempts = 0;
bool wifiPortalRetryRunning = false;
// One retry is stopped after this long. The hotspot shares the radio with it, and is off the air
// while the station scans the other channels.
const uint32_t WIFI_PORTAL_RETRY_ATTEMPT_MS = 12000;
// The retries wait while someone has the setup page open (it polls /data every 3 s), not merely while a
// phone is on the hotspot: phones rejoin a known hotspot by themselves, and one doing that after a power
// cut kept the receiver off the home network for as long as it stayed.
const uint32_t WIFI_PORTAL_PAGE_OPEN_MS = 120000;
uint32_t setupPageLastSeenMs = 0;  // 0: not since boot
// 2026-12-23: a mistyped name or password left no usable hotspot. Auto-reconnect restarted the
// failed join without a pause, so the hotspot kept dropping off the air. It is now off in the portal.
// Credentials saved from the phone also carry "unproven" until they have joined once: if they fail,
// the portal opens at once (no retry reboots) and says what was wrong.
bool wifiCredentialsUnproven = false;
volatile uint8_t wifiLastDisconnectReason = 0;
char wifiJoinProblem[72] = "";
bool storedWifiLoaded = false;
char configuredWifiSsid[64] = "";
char configuredWifiPassword[96] = "";
char activeWifiSsid[64] = "";
char activeWifiPassword[96] = "";
uint32_t wifiLastHealthCheckMs = 0;
uint32_t wifiDisconnectedSinceMs = 0;
uint32_t wifiLastConnectedMs = 0;
uint32_t wifiLastReconnectAttemptMs = 0;
uint32_t wifiDisconnectCount = 0;
uint32_t wifiReconnectAttemptTotal = 0;
uint32_t wifiReconnectAttempts = 0;
uint32_t nextWifiReconnectMs = 0;

#if TREEBEARD_ENABLE_DISPLAY  // WifiScreens.h
void renderWifiConnectingScreen(const char* ssid, const char* source);
void renderWifiSetupScreen(const char* reason);
void renderWifiSavedScreen();
void renderWifiRetryScreen(const char* ssid, uint8_t attempt, uint8_t maxAttempts);
#endif

IPAddress currentIpAddress()
{
#if TREEBEARD_ENABLE_WIFI
  return wifiStationConnected ? WiFi.localIP() : WiFi.softAPIP();
#else
  return IPAddress(0, 0, 0, 0);
#endif
}

const char* currentNetworkMode()
{
#if TREEBEARD_ENABLE_WIFI
  if (wifiStationConnected)
  {
    return "station";
  }
  if (wifiStationDesired && !wifiSetupPortalActive)
  {
    return "reconnecting";
  }
  if (wifiLocalOnly && !wifiSetupPortalActive)
  {
    return "local-only";
  }
  return "access-point";
#else
  return "offline";
#endif
}

bool hasUsableStationConnection()
{
#if TREEBEARD_ENABLE_WIFI
  if (WiFi.status() != WL_CONNECTED)
  {
    return false;
  }
  IPAddress ip = WiFi.localIP();
  return ip[0] != 0 || ip[1] != 0 || ip[2] != 0 || ip[3] != 0;
#else
  return false;
#endif
}

bool loadStoredWifiConfig()
{
  storedWifiLoaded = false;
  wifiLocalOnly = false;
  wifiCredentialsUnproven = false;
  configuredWifiSsid[0] = '\0';
  configuredWifiPassword[0] = '\0';

  if (!LittleFS.exists(WIFI_CONFIG_PATH))
  {
    return false;
  }

  File file = LittleFS.open(WIFI_CONFIG_PATH, "r");
  if (!file)
  {
    return false;
  }

  StaticJsonDocument<512> doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error)
  {
    return false;
  }

  const char* ssid = doc["ssid"] | "";
  const char* password = doc["password"] | "";
  wifiLocalOnly = doc["localOnly"] | false;
  if (ssid == nullptr || ssid[0] == '\0')
  {
    return wifiLocalOnly;
  }

  strlcpy(configuredWifiSsid, ssid, sizeof(configuredWifiSsid));
  strlcpy(configuredWifiPassword, password == nullptr ? "" : password, sizeof(configuredWifiPassword));
  wifiCredentialsUnproven = doc["unproven"] | false;  // absent in files from before 2026-12-23
  storedWifiLoaded = true;
  return true;
}

// The saved network has joined: from now on a failure is an outage, not a typo.
void markWifiCredentialsProven()
{
  wifiJoinProblem[0] = '\0';
  if (!wifiCredentialsUnproven || !storedWifiLoaded)
  {
    return;
  }
  StaticJsonDocument<512> doc;
  doc["localOnly"] = wifiLocalOnly;
  doc["ssid"] = configuredWifiSsid;
  doc["password"] = configuredWifiPassword;
  if (writeJsonFileAtomically(WIFI_CONFIG_PATH, doc))
  {
    wifiCredentialsUnproven = false;
  }
}

void describeWifiJoinProblem(const char* ssid)
{
#if TREEBEARD_ENABLE_WIFI
  switch (wifiLastDisconnectReason)
  {
    case WIFI_REASON_NO_AP_FOUND:
      snprintf(wifiJoinProblem, sizeof(wifiJoinProblem), "Can't find \"%.22s\" - check the name", ssid);
      break;
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
      snprintf(wifiJoinProblem, sizeof(wifiJoinProblem), "Can't join \"%.22s\" - check the password", ssid);
      break;
    default:
      snprintf(wifiJoinProblem, sizeof(wifiJoinProblem), "Can't join \"%.22s\" - check name and password", ssid);
      break;
  }
#else
  (void)ssid;
#endif
}

void clearWifiRetryState()
{
  if (LittleFS.exists(WIFI_RETRY_STATE_PATH))
  {
    LittleFS.remove(WIFI_RETRY_STATE_PATH);
  }
}

uint8_t loadWifiRetryCount()
{
  if (!LittleFS.exists(WIFI_RETRY_STATE_PATH))
  {
    return 0;
  }

  File file = LittleFS.open(WIFI_RETRY_STATE_PATH, "r");
  if (!file)
  {
    return 0;
  }

  StaticJsonDocument<96> doc;
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  if (error)
  {
    return 0;
  }
  return (uint8_t)constrain((int)(doc["count"] | 0), 0, 10);
}

void saveWifiRetryCount(uint8_t count)
{
  StaticJsonDocument<96> doc;
  doc["count"] = count;
  doc["updatedMs"] = millis();

  writeJsonFileAtomically(WIFI_RETRY_STATE_PATH, doc);
}

String wifiStatusJson()
{
  StaticJsonDocument<768> doc;
  doc["networkMode"] = currentNetworkMode();
  doc["ip"] = currentIpAddress().toString();
  doc["setupSsid"] = AP_SSID;
  doc["setupPassword"] = AP_PASSWORD;
  doc["setupUrl"] = "http://192.168.4.1/app";
  doc["hasStoredCredentials"] = storedWifiLoaded;
  doc["configuredSsid"] = configuredWifiSsid;
  doc["localOnly"] = wifiLocalOnly;
  doc["setupPortalActive"] = wifiSetupPortalActive;
  doc["setupPortalRetryingSavedNetwork"] = wifiPortalRetryingSavedNetwork;
  doc["setupPortalRetryAttempts"] = wifiPortalRetryAttempts;
  doc["joinProblem"] = (const char*)wifiJoinProblem;
#if TREEBEARD_ENABLE_WIFI
  doc["connectedSsid"] = wifiStationConnected ? WiFi.SSID() : "";
  doc["rssi"] = wifiStationConnected ? WiFi.RSSI() : 0;
  doc["stationDesired"] = wifiStationDesired;
  doc["wifiStatus"] = (int)WiFi.status();
  doc["disconnectCount"] = wifiDisconnectCount;
  doc["disconnectedSinceMs"] = wifiDisconnectedSinceMs;
  doc["lastConnectedMs"] = wifiLastConnectedMs;
  doc["lastReconnectAttemptMs"] = wifiLastReconnectAttemptMs;
  doc["reconnectAttempts"] = wifiReconnectAttempts;
  doc["reconnectAttemptTotal"] = wifiReconnectAttemptTotal;
#else
  doc["connectedSsid"] = "";
  doc["rssi"] = 0;
#endif

  String output;
  serializeJson(doc, output);
  return output;
}

bool writeWifiConfigJson(const String& body)
{
  StaticJsonDocument<512> doc;
  DeserializationError error = deserializeJson(doc, body);
  if (error)
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"invalid json\"}");
    return false;
  }

  const char* ssid = doc["ssid"] | "";
  const char* password = doc["password"] | "";
  bool localOnly = doc["localOnly"] | false;
  if (!localOnly && (ssid == nullptr || ssid[0] == '\0'))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"ssid required\"}");
    return false;
  }
  if (ssid != nullptr && strlen(ssid) >= sizeof(configuredWifiSsid))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"ssid too long\"}");
    return false;
  }
  if (password != nullptr && strlen(password) >= sizeof(configuredWifiPassword))
  {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"password too long\"}");
    return false;
  }

  StaticJsonDocument<512> stored;
  stored["localOnly"] = localOnly;
  const bool hasSsid = ssid != nullptr && ssid[0] != '\0';
  const bool preserveExistingPassword = hasSsid && storedWifiLoaded && strcmp(ssid, configuredWifiSsid) == 0 && (password == nullptr || password[0] == '\0');
  char passwordToSave[sizeof(configuredWifiPassword)];
  strlcpy(passwordToSave, preserveExistingPassword ? configuredWifiPassword : (password == nullptr ? "" : password), sizeof(passwordToSave));
  stored["ssid"] = hasSsid ? ssid : "";
  stored["password"] = passwordToSave;
  const bool unproven = hasSsid && (wifiCredentialsUnproven || !storedWifiLoaded || strcmp(ssid, configuredWifiSsid) != 0 ||
                                    strcmp(passwordToSave, configuredWifiPassword) != 0);
  if (unproven) stored["unproven"] = true;

  if (!writeJsonFileAtomically(WIFI_CONFIG_PATH, stored))
  {
    server.send(500, "application/json", "{\"ok\":false,\"error\":\"could not write wifi config\"}");
    return false;
  }

  wifiLocalOnly = localOnly;
  strlcpy(configuredWifiSsid, hasSsid ? ssid : "", sizeof(configuredWifiSsid));
  strlcpy(configuredWifiPassword, passwordToSave, sizeof(configuredWifiPassword));
  storedWifiLoaded = hasSsid;
  wifiCredentialsUnproven = unproven;
  clearWifiRetryState();
  if (TREEBEARD_FORCE_WIFI_SETUP != 0)
  {
    File unlockFile = LittleFS.open(FORCE_WIFI_SETUP_UNLOCK_PATH, "w");
    if (unlockFile)
    {
      unlockFile.print("1");
      unlockFile.close();
    }
  }
  pendingRestartMs = millis() + 900;
  renderWifiSavedScreen();
  server.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
  return true;
}

bool forgetWifiConfig()
{
  if (LittleFS.exists(WIFI_CONFIG_PATH))
  {
    LittleFS.remove(WIFI_CONFIG_PATH);
  }
  wifiLocalOnly = false;
  wifiSetupPortalActive = true;
  storedWifiLoaded = false;
  configuredWifiSsid[0] = '\0';
  configuredWifiPassword[0] = '\0';
  if (LittleFS.exists(FORCE_WIFI_SETUP_UNLOCK_PATH))
  {
    LittleFS.remove(FORCE_WIFI_SETUP_UNLOCK_PATH);
  }
  clearWifiRetryState();
  pendingRestartMs = millis() + 900;
  renderWifiSavedScreen();
  server.send(200, "application/json", "{\"ok\":true,\"restart\":true}");
  return true;
}
