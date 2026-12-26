// Everything the receiver asks of the cloud, on one task: sign-up, settings, each plant's learned range, and uploads.
// One connection at a time, with Bluetooth scanning paused while it is open.
#pragma once

#if TREEBEARD_ENABLE_WIFI
// Trusted root CAs used instead of secureClient.setInsecure() so outbound cloud calls actually
// validate the server certificate, rather than accepting anything. Pinning the ROOT (not the
// leaf/intermediate Supabase presents) means this survives routine cert rotation -- roots change
// on a timescale of years/decades, not weeks. Two roots are included because Supabase's edge
// currently presents a GTS Root R4 cross-signed by the long-lived GlobalSign Root CA (for older
// trust stores) rather than the modern self-signed GTS Root R4; either one alone completes a
// chain that the other configuration would need.
static const char TREEBEARD_TRUSTED_ROOT_CA_PEM[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIICCTCCAY6gAwIBAgINAgPlwGjvYxqccpBQUjAKBggqhkjOPQQDAzBHMQswCQYD
VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG
A1UEAxMLR1RTIFJvb3QgUjQwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw
WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz
IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjQwdjAQBgcqhkjOPQIBBgUrgQQAIgNi
AATzdHOnaItgrkO4NcWBMHtLSZ37wWHO5t5GvWvVYRg1rkDdc/eJkTBa6zzuhXyi
QHY7qca4R9gq55KRanPpsXI5nymfopjTX15YhmUPoYRlBtHci8nHc8iMai/lxKvR
HYqjQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW
BBSATNbrdP9JNqPV2Py1PsVq8JQdjDAKBggqhkjOPQQDAwNpADBmAjEA6ED/g94D
9J+uHXqnLrmvT/aDHQ4thQEd0dlq7A/Cr8deVl5c1RxYIigL9zC2L7F8AjEA8GE8
p/SgguMh1YQdc4acLa/KNJvxn7kjNuK8YAOdgLOaVsjh4rsUecrNIdSUtUlD
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDdTCCAl2gAwIBAgILBAAAAAABFUtaw5QwDQYJKoZIhvcNAQEFBQAwVzELMAkG
A1UEBhMCQkUxGTAXBgNVBAoTEEdsb2JhbFNpZ24gbnYtc2ExEDAOBgNVBAsTB1Jv
b3QgQ0ExGzAZBgNVBAMTEkdsb2JhbFNpZ24gUm9vdCBDQTAeFw05ODA5MDExMjAw
MDBaFw0yODAxMjgxMjAwMDBaMFcxCzAJBgNVBAYTAkJFMRkwFwYDVQQKExBHbG9i
YWxTaWduIG52LXNhMRAwDgYDVQQLEwdSb290IENBMRswGQYDVQQDExJHbG9iYWxT
aWduIFJvb3QgQ0EwggEiMA0GCSqGSIb3DQEBAQUAA4IBDwAwggEKAoIBAQDaDuaZ
jc6j40+Kfvvxi4Mla+pIH/EqsLmVEQS98GPR4mdmzxzdzxtIK+6NiY6arymAZavp
xy0Sy6scTHAHoT0KMM0VjU/43dSMUBUc71DuxC73/OlS8pF94G3VNTCOXkNz8kHp
1Wrjsok6Vjk4bwY8iGlbKk3Fp1S4bInMm/k8yuX9ifUSPJJ4ltbcdG6TRGHRjcdG
snUOhugZitVtbNV4FpWi6cgKOOvyJBNPc1STE4U6G7weNLWLBYy5d4ux2x8gkasJ
U26Qzns3dLlwR5EiUWMWea6xrkEmCMgZK9FGqkjWZCrXgzT/LCrBbBlDSgeF59N8
9iFo7+ryUp9/k5DPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNVHRMBAf8E
BTADAQH/MB0GA1UdDgQWBBRge2YaRQ2XyolQL30EzTSo//z9SzANBgkqhkiG9w0B
AQUFAAOCAQEA1nPnfE920I2/7LqivjTFKDK1fPxsnCwrvQmeU79rXqoRSLblCKOz
yj1hTdNGCbM+w6DjY1Ub8rrvrTnhQ7k4o+YviiY776BQVvnGCv04zcQLcFGUl5gE
38NflNUVyRRBnMRddWQVDf9VMOyGj/8N7yy5Y0b2qvzfvGn9LhJIZJrglfCm7ymP
AbEVtQwdpf5pLGkkeB6zpxxxYu7KyJesF12KwvhHhm4qxFYxldBniYUr+WymXUad
DKqC5JlR3XC321Y9YeRq4VzW9v493kHMB65jUr9TU/Qr6cf9tveCX4XSQRjbgbME
HMUfpIBvFSDJ3gyICh3WZlXi/EjJKSZp4A==
-----END CERTIFICATE-----
)PEM";

void setCloudLastError(const char* error)
{
  strlcpy(cloudLastError, error == nullptr ? "" : error, sizeof(cloudLastError));
}

void setCloudBootstrapLastError(const char* error)
{
  strlcpy(cloudBootstrapLastError, error == nullptr ? "" : error, sizeof(cloudBootstrapLastError));
}

void setCloudConfigLastError(const char* error)
{
  strlcpy(cloudConfigLastError, error == nullptr ? "" : error, sizeof(cloudConfigLastError));
}

bool applyCloudUiConfig(JsonVariantConst configValue, uint32_t remoteVersion)
{
  if (configValue.isNull())
  {
    return false;
  }

  DynamicJsonDocument nextConfig(12288);
  nextConfig.set(configValue);
  JsonObject root = nextConfig.as<JsonObject>();
  if (root.isNull())
  {
    return false;
  }

  JsonObject meta = root["_meta"].to<JsonObject>();
  meta["schema"] = 1;
  meta["version"] = remoteVersion > 0 ? remoteVersion : uiConfigVersion + 1;
  meta["updatedMs"] = millis();
  meta["updatedBy"] = "cloud";

  if (!writeJsonFileAtomically(UI_PATH, UI_CLOUD_TEMP_PATH, nextConfig))
  {
    return false;
  }
  staleSeconds = nextConfig["staleSeconds"] | DEFAULT_STALE_SECONDS;
  cacheTemperatureCompensationModes(nextConfig.as<JsonVariantConst>());
  cacheUiMetadata(nextConfig["_meta"]);
  displayDirty = true;
  scheduleCloudSnapshotAfterStateChange();
  return true;
}

// A failed HTTPClient::begin() can leave resources live until destruction. Each paced
// operation now owns fresh client objects (a reused secure-client context repeatedly failed
// after its first successful live request); explicitly stop both paths before their scope
// ends so TLS is released while the request payload still has a deterministic lifetime.
void stopCloudClients(WiFiClientSecure& secureClient, WiFiClient& plainClient)
{
  secureClient.stop();
  plainClient.stop();
}

void beginCloudRadioSlot()
{
#if TREEBEARD_ENABLE_BLE
  cloudRadioExclusive = true;
  lastRadioSlotAtMs = millis();
  lastRadioSlotWasScanning = bleScan != nullptr && bleScan->isScanning();
  uint32_t stopStartMs = millis();
  if (bleScan != nullptr)
  {
    bleScan->stop();
  }
  lastRadioSlotStopCallMs = millis() - stopStartMs;
  // Let the controller finish the scan-stop event before starting TCP/TLS on the same RF.
  vTaskDelay(pdMS_TO_TICKS(75));
  lastRadioSlotStillScanningAfterSettle = bleScan != nullptr && bleScan->isScanning();
#endif
}

void endCloudRadioSlot()
{
#if TREEBEARD_ENABLE_BLE
  cloudRadioExclusive = false;
#endif
}

// 2026-08-30: total free heap alone does not guarantee the snapshot uploader's TLS connect
// can proceed - WiFiClientSecure's mbedTLS session needs a contiguous allocation, and
// fragmentation can leave the largest free block well under total free heap even when the
// plain free-heap guard above passes. Live evidence: a running receiver reported 60648 bytes
// total free (comfortably over CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES) but only 20468 bytes in its
// largest internal free block, and its snapshot uploads were failing with a generic
// "connection refused".
//
// CORRECTED same day, after a first attempt at this fix used 49152 (48KiB) and a threshold
// this high blocked ALL FIVE cloud functions on a freshly-booted device, whose largest
// contiguous internal block never exceeded ~34804 bytes even brand new (this receiver's own
// GFX framebuffer/BLE/WebServer/LittleFS static allocations apparently leave less headroom
// than assumed) - including config-pull/display-sync, which were succeeding fine before any
// of this change. That ruled out "single 30-40KB contiguous allocation" as this board's real
// constraint. Scoped down to ONLY the snapshot uploader (see its use below, after the JSON
// batch payload - the largest, most fragmentation-prone allocation in this whole call chain -
// has already been built) with a lower threshold: comfortably above the one confirmed-failing
// datapoint (20468) while leaving real operating margin below the ~34804 fresh-boot ceiling.
// This is calibration from two data points, not a proven exact mbedTLS requirement - if
// snapshot uploads still intermittently fail at this threshold, check the added
// largestFreeBlockInternalBytes/psramFreeBytes health fields before raising it again.
const uint32_t CLOUD_SNAPSHOT_MIN_LARGEST_INTERNAL_BLOCK_BYTES = 24576;

// 2026-11-10: mbedTLS allocates from PSRAM first (installTlsPsramAllocator()). The core's
// sdkconfig pins it to internal RAM (CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC), where this receiver's
// largest free block sits at 31,732 bytes on nearly every reading; on 11-10 that gave 104
// MBEDTLS_ERR_SSL_ALLOC_FAILED (-32512) connects in 11.6 h, a low-water of 7,680 bytes free and
// a boot that followed two panics, with 8 MB of PSRAM unused. ESP-IDF supports mbedTLS in
// external RAM (CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC); this is its runtime equivalent, with an
// internal fall-back when PSRAM is full. The core's own esp_mbedtls_mem_free is heap_caps_free,
// so blocks allocated before the swap are freed correctly by the new pair.
bool tlsAllocatorInPsram = false;

static void* treebeardTlsCalloc(size_t count, size_t size)
{
  return heap_caps_calloc_prefer(count, size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                 MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

static void treebeardTlsFree(void* pointer)
{
  heap_caps_free(pointer);
}

void installTlsPsramAllocator()
{
  if (ESP.getPsramSize() == 0)
  {
    Serial.println("[Treebeard boot] no PSRAM: mbedTLS stays in internal RAM");
    return;
  }
  tlsAllocatorInPsram = mbedtls_platform_set_calloc_free(treebeardTlsCalloc, treebeardTlsFree) == 0;
  Serial.println(tlsAllocatorInPsram ? "[Treebeard boot] mbedTLS allocates from PSRAM"
                                     : "[Treebeard boot] mbedTLS allocator swap FAILED");
}

bool cloudHeapHasContiguousRoomForTls()
{
  // With the TLS buffers in PSRAM the internal ceiling no longer limits a connect.
  const uint32_t caps = tlsAllocatorInPsram ? (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
                                            : (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return heap_caps_get_largest_free_block(caps) >= CLOUD_SNAPSHOT_MIN_LARGEST_INTERNAL_BLOCK_BYTES;
}

void runCloudBootstrap(uint32_t now)
{
  if (strlen(TREEBEARD_CLOUD_BOOTSTRAP_URL) == 0)
  {
    nextCloudBootstrapMs = 0;
    return;
  }

  if (cloudUploadUrl[0] != '\0' && cloudApiToken[0] != '\0')
  {
    nextCloudBootstrapMs = 0;
    return;
  }

  if (nextCloudBootstrapMs == 0)
  {
    nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_FIRST_TRY_MS;
    return;
  }

  if ((int32_t)(now - nextCloudBootstrapMs) < 0)
  {
    return;
  }

  wifiStationConnected = hasUsableStationConnection();
  if (!wifiStationConnected)
  {
    setCloudBootstrapLastError("waiting for station WiFi");
    nextCloudBootstrapMs = now + 10000UL;
    return;
  }

  uint32_t freeHeapBeforeBootstrap = ESP.getFreeHeap();
  if (freeHeapBeforeBootstrap < minFreeHeapEverBytes) minFreeHeapEverBytes = freeHeapBeforeBootstrap;
  if (freeHeapBeforeBootstrap < CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES)
  {
    setCloudBootstrapLastError("skipped: low heap");
    nextCloudBootstrapMs = now + CLOUD_LOW_HEAP_RETRY_MS;
    return;
  }

  const bool isHttps = strncmp(TREEBEARD_CLOUD_BOOTSTRAP_URL, "https://", 8) == 0;
  const bool isHttp = strncmp(TREEBEARD_CLOUD_BOOTSTRAP_URL, "http://", 7) == 0;
  if (!isHttps && !isHttp)
  {
    cloudBootstrapLastAttemptMs = now;
    cloudBootstrapLastHttpStatus = 0;
    setCloudBootstrapLastError("bootstrap URL must start with http:// or https://");
    nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_RETRY_MS;
    return;
  }

  Serial.print("[Treebeard cloud] bootstrapping receiver at ");
  Serial.println(TREEBEARD_CLOUD_BOOTSTRAP_URL);

  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  HTTPClient http;
  bool began = false;
  if (isHttps)
  {
    secureClient.setCACert(TREEBEARD_TRUSTED_ROOT_CA_PEM);
    began = http.begin(secureClient, TREEBEARD_CLOUD_BOOTSTRAP_URL);
  }
  else
  {
    began = http.begin(plainClient, TREEBEARD_CLOUD_BOOTSTRAP_URL);
  }

  cloudBootstrapLastAttemptMs = now;
  cloudBootstrapLastHttpStatus = 0;
  if (!began)
  {
    // 2026-08-23: same defensive cleanup as runCloudSnapshotUploader() - a failed connect
    // attempt has been observed to leave real resources (heap, and possibly a TCP/TLS
    // session) unrecovered without an explicit stop(), across every one of these five
    // cloud call sites, not just the snapshot uploader.
    stopCloudClients(secureClient, plainClient);
    setCloudBootstrapLastError("could not start HTTP client");
    nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_RETRY_MS;
    return;
  }

  StaticJsonDocument<512> requestDoc;
  requestDoc["receiverId"] = receiverId;
  requestDoc["receiverSecret"] = receiverSecret;
  requestDoc["claimCode"] = receiverClaimCode;
  requestDoc["build"] = TREEBEARD_BUILD_TAG;
  String payload;
  serializeJson(requestDoc, payload);

  http.setTimeout(8000);
  http.addHeader("Content-Type", "application/json");
  int status = http.POST(payload);
  cloudBootstrapLastHttpStatus = status;

  if (status >= 200 && status < 300)
  {
    String response = http.getString();
    StaticJsonDocument<1024> responseDoc;
    DeserializationError error = deserializeJson(responseDoc, response);
    const char* uploadUrl = responseDoc["uploadUrl"] | "";
    const char* apiToken = responseDoc["apiToken"] | "";
    uint32_t syncIntervalSeconds = constrain((uint32_t)(responseDoc["syncIntervalSeconds"] | CLOUD_SYNC_DEFAULT_SECONDS), 60UL, 86400UL);

    if (error || uploadUrl[0] == '\0' || apiToken[0] == '\0')
    {
      setCloudBootstrapLastError("invalid bootstrap response");
      nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_RETRY_MS;
    }
    else if (strlen(uploadUrl) >= sizeof(cloudUploadUrl) || strlen(apiToken) >= sizeof(cloudApiToken))
    {
      setCloudBootstrapLastError("bootstrap response too long");
      nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_RETRY_MS;
    }
    else
    {
      cloudEnabled = true;
      strlcpy(cloudUploadUrl, uploadUrl, sizeof(cloudUploadUrl));
      strlcpy(cloudApiToken, apiToken, sizeof(cloudApiToken));
      cloudSyncIntervalSeconds = syncIntervalSeconds;
      if (persistCloudConfig())
      {
        cloudBootstrapLastSuccessMs = millis();
        setCloudBootstrapLastError("");
        nextCloudBootstrapMs = 0;
        nextCloudSyncMs = millis() + 5000UL;
        nextCloudFullSnapshotMs = millis() + CLOUD_FULL_SNAPSHOT_INTERVAL_MS;
        Serial.println("[Treebeard cloud] bootstrap ok; cloud sync enabled");
      }
      else
      {
        setCloudBootstrapLastError("could not write cloud config");
        nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_RETRY_MS;
      }
    }
  }
  else if (status > 0)
  {
    String response = http.getString();
    String error = "HTTP ";
    error += status;
    if (response.length() > 0)
    {
      StaticJsonDocument<384> errorDoc;
      DeserializationError parseError = deserializeJson(errorDoc, response);
      const char* serverError = errorDoc["error"] | "";
      error += ": ";
      if (!parseError && serverError[0] != '\0')
      {
        error += serverError;
      }
      else
      {
        error += response.substring(0, 64);
      }
    }
    setCloudBootstrapLastError(error.c_str());
    nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_RETRY_MS;
    Serial.print("[Treebeard cloud] bootstrap failed: ");
    Serial.println(error);
  }
  else
  {
    String error = http.errorToString(status);
    setCloudBootstrapLastError(error.c_str());
    nextCloudBootstrapMs = now + CLOUD_BOOTSTRAP_RETRY_MS;
    Serial.print("[Treebeard cloud] bootstrap failed: ");
    Serial.println(error);
  }

  http.end();
  stopCloudClients(secureClient, plainClient);
}

void runCloudConfigPull(uint32_t now)
{
  if (!cloudEnabled || cloudUploadUrl[0] == '\0' || cloudApiToken[0] == '\0')
  {
    nextCloudConfigPullMs = 0;
    return;
  }

  if (nextCloudConfigPullMs == 0)
  {
    nextCloudConfigPullMs = now + 10000UL;
    return;
  }

  if ((int32_t)(now - nextCloudConfigPullMs) < 0)
  {
    return;
  }

  wifiStationConnected = hasUsableStationConnection();
  if (!wifiStationConnected)
  {
    setCloudConfigLastError("waiting for station WiFi");
    nextCloudConfigPullMs = now + 10000UL;
    return;
  }

  uint32_t freeHeapBeforeConfigPull = ESP.getFreeHeap();
  if (freeHeapBeforeConfigPull < minFreeHeapEverBytes) minFreeHeapEverBytes = freeHeapBeforeConfigPull;
  if (freeHeapBeforeConfigPull < CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES)
  {
    setCloudConfigLastError("skipped: low heap");
    nextCloudConfigPullMs = now + CLOUD_LOW_HEAP_RETRY_MS;
    return;
  }

  const bool isHttps = strncmp(cloudUploadUrl, "https://", 8) == 0;
  const bool isHttp = strncmp(cloudUploadUrl, "http://", 7) == 0;
  if (!isHttps && !isHttp)
  {
    cloudConfigLastAttemptMs = now;
    cloudConfigLastHttpStatus = 0;
    setCloudConfigLastError("uploadUrl must start with http:// or https://");
    nextCloudConfigPullMs = now + CLOUD_CONFIG_PULL_INTERVAL_MS;
    return;
  }

  String configUrl = cloudUploadUrl;
  configUrl += configUrl.indexOf('?') >= 0 ? "&" : "?";
  configUrl += "config=1&receiverId=";
  configUrl += receiverId;
  configUrl += "&currentVersion=";
  configUrl += String(uiConfigVersion);

  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  HTTPClient http;
  bool began = false;
  if (isHttps)
  {
    secureClient.setCACert(TREEBEARD_TRUSTED_ROOT_CA_PEM);
    began = http.begin(secureClient, configUrl);
  }
  else
  {
    began = http.begin(plainClient, configUrl);
  }

  cloudConfigLastAttemptMs = now;
  cloudConfigLastHttpStatus = 0;
  if (!began)
  {
    stopCloudClients(secureClient, plainClient);
    setCloudConfigLastError("could not start HTTP client");
    nextCloudConfigPullMs = now + CLOUD_CONFIG_PULL_INTERVAL_MS;
    return;
  }

  http.setTimeout(8000);
  String auth = "Bearer ";
  auth += cloudApiToken;
  http.addHeader("Authorization", auth);

  int status = http.GET();
  cloudConfigLastHttpStatus = status;
  if (status >= 200 && status < 300)
  {
    String response = http.getString();
    DynamicJsonDocument responseDoc(12288);
    DeserializationError error = deserializeJson(responseDoc, response);
    JsonObject configRow = responseDoc["config"].as<JsonObject>();
    uint32_t remoteVersion = configRow["config_version"] | 0;
    if (error)
    {
      setCloudConfigLastError("invalid config response");
    }
    else if (configRow.isNull())
    {
      setCloudConfigLastError("");
      cloudConfigLastSuccessMs = millis();
    }
    else if (remoteVersion <= uiConfigVersion)
    {
      setCloudConfigLastError("");
      cloudConfigLastSuccessMs = millis();
    }
    else if (applyCloudUiConfig(configRow["config"], remoteVersion))
    {
      setCloudConfigLastError("");
      cloudConfigLastSuccessMs = millis();
      Serial.print("[Treebeard cloud] applied config v");
      Serial.println(remoteVersion);
    }
    else
    {
      setCloudConfigLastError("could not apply cloud config");
    }
  }
  else if (status > 0)
  {
    String error = "HTTP ";
    error += status;
    setCloudConfigLastError(error.c_str());
  }
  else
  {
    String error = http.errorToString(status);
    setCloudConfigLastError(error.c_str());
  }

  http.end();
  stopCloudClients(secureClient, plainClient);
  nextCloudConfigPullMs = millis() + CLOUD_CONFIG_PULL_INTERVAL_MS;
}

void setCloudDisplayLastError(const char* error)
{
  strlcpy(cloudDisplayLastError, error == nullptr ? "" : error, sizeof(cloudDisplayLastError));
}

void runCloudDisplaySettings(uint32_t now)
{
  if (!cloudEnabled || cloudUploadUrl[0] == '\0' || cloudApiToken[0] == '\0')
  {
    nextCloudDisplaySyncMs = 0;
    return;
  }
  if (nextCloudDisplaySyncMs == 0)
  {
    nextCloudDisplaySyncMs = now + 5000UL;
    return;
  }
  if ((int32_t)(now - nextCloudDisplaySyncMs) < 0)
  {
    return;
  }

  wifiStationConnected = hasUsableStationConnection();
  if (!wifiStationConnected)
  {
    setCloudDisplayLastError("waiting for station WiFi");
    nextCloudDisplaySyncMs = now + 10000UL;
    return;
  }

  uint32_t freeHeapBeforeDisplaySync = ESP.getFreeHeap();
  if (freeHeapBeforeDisplaySync < minFreeHeapEverBytes) minFreeHeapEverBytes = freeHeapBeforeDisplaySync;
  if (freeHeapBeforeDisplaySync < CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES)
  {
    setCloudDisplayLastError("skipped: low heap");
    nextCloudDisplaySyncMs = now + CLOUD_LOW_HEAP_RETRY_MS;
    return;
  }

  DisplaySettings outgoing;
  portENTER_CRITICAL(&displaySettingsMux);
  outgoing = displaySettings;
  portEXIT_CRITICAL(&displaySettingsMux);
  const bool sendingUpdate = outgoing.pendingCloudUpdate && cloudDisplayApiReady;

  String url = cloudUploadUrl;
  url += url.indexOf('?') >= 0 ? "&" : "?";
  url += "display=1&receiverId=";
  url += receiverId;
  if (!sendingUpdate)
  {
    url += "&currentVersion=";
    url += String(outgoing.version);
  }

  const bool isHttps = strncmp(cloudUploadUrl, "https://", 8) == 0;
  const bool isHttp = strncmp(cloudUploadUrl, "http://", 7) == 0;
  if (!isHttps && !isHttp)
  {
    setCloudDisplayLastError("uploadUrl must start with http:// or https://");
    nextCloudDisplaySyncMs = now + CLOUD_DISPLAY_PULL_INTERVAL_MS;
    return;
  }

  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  HTTPClient http;
  bool began = false;
  if (isHttps)
  {
    secureClient.setCACert(TREEBEARD_TRUSTED_ROOT_CA_PEM);
    began = http.begin(secureClient, url);
  }
  else
  {
    began = http.begin(plainClient, url);
  }
  cloudDisplayLastAttemptMs = now;
  cloudDisplayLastHttpStatus = 0;
  if (!began)
  {
    stopCloudClients(secureClient, plainClient);
    setCloudDisplayLastError("could not start HTTP client");
    nextCloudDisplaySyncMs = now + CLOUD_DISPLAY_PULL_INTERVAL_MS;
    return;
  }

  http.setTimeout(8000);
  String auth = "Bearer ";
  auth += cloudApiToken;
  http.addHeader("Authorization", auth);
  int status;
  if (sendingUpdate)
  {
    StaticJsonDocument<384> requestDoc;
    requestDoc["receiverId"] = receiverId;
    requestDoc["brightnessPercent"] = outgoing.brightnessPercent;
    requestDoc["screenOn"] = outgoing.screenOn;
    requestDoc["baseVersion"] = outgoing.version;
    String requestBody;
    serializeJson(requestDoc, requestBody);
    http.addHeader("Content-Type", "application/json");
    status = http.POST(requestBody);
  }
  else
  {
    status = http.GET();
  }
  cloudDisplayLastHttpStatus = status;
  // Always retain the Edge Function's structured error body. The old path reduced every
  // HTTP failure to just "HTTP 400", which made the deployed display-settings RPC failure
  // impossible to distinguish from payload/auth/version errors at the receiver.
  String response = status > 0 ? http.getString() : "";
  bool displaySyncSucceeded = false;

  if (status >= 200 && status < 300)
  {
    StaticJsonDocument<1024> responseDoc;
    DeserializationError error = deserializeJson(responseDoc, response);
    JsonObject settings = responseDoc["settings"].as<JsonObject>();
    if (error || !(responseDoc["ok"] | false))
    {
      setCloudDisplayLastError("invalid display settings response");
    }
    else if ((responseDoc["displaySettingsApi"] | 0) != 1)
    {
      // Safe staged rollout: older receiver-snapshot code ignores display=1
      // and would treat a POST as a normal snapshot. Never send a settings
      // POST until a GET explicitly advertises the v1 display protocol.
      cloudDisplayApiReady = false;
      setCloudDisplayLastError("backend display API upgrade required");
    }
    else if (settings.isNull())
    {
      cloudDisplayApiReady = true;
      setCloudDisplayLastError("");
      cloudDisplayLastSuccessMs = millis();
      displaySyncSucceeded = true;
    }
    else
    {
      uint8_t brightness = (uint8_t)constrain((int)(settings["brightnessPercent"] | DEFAULT_BRIGHTNESS_PERCENT), 1, 100);
      bool screenOn = settings["screenOn"] | true;
      uint32_t version = settings["settingsVersion"] | 0;
      const char* updatedBy = settings["updatedBy"] | "cloud";
      cloudDisplayApiReady = true;
      if (sendingUpdate)
      {
        bool stillCurrent;
        portENTER_CRITICAL(&displaySettingsMux);
        displaySettings.version = max(displaySettings.version, version);
        stillCurrent = displaySettings.localGeneration == outgoing.localGeneration &&
          displaySettings.brightnessPercent == outgoing.brightnessPercent &&
          displaySettings.screenOn == outgoing.screenOn;
        if (stillCurrent)
        {
          displaySettings.pendingCloudUpdate = false;
          strlcpy(displaySettings.updatedBy, updatedBy, sizeof(displaySettings.updatedBy));
        }
        portEXIT_CRITICAL(&displaySettingsMux);
        persistDisplaySettings();
      }
      else if (!outgoing.pendingCloudUpdate)
      {
        applyRemoteDisplaySettings(brightness, screenOn, version, updatedBy);
      }
      setCloudDisplayLastError("");
      cloudDisplayLastSuccessMs = millis();
      displaySyncSucceeded = true;
      Serial.print("[Treebeard cloud] display settings v");
      Serial.println(version);
    }
  }
  else if (status > 0)
  {
    String error = "HTTP ";
    error += status;
    if (response.length() > 0)
    {
      StaticJsonDocument<384> errorDoc;
      DeserializationError parseError = deserializeJson(errorDoc, response);
      const char* backendError = parseError ? nullptr : errorDoc["error"] | nullptr;
      if (backendError != nullptr && backendError[0] != '\0')
      {
        error += ": ";
        error += backendError;
      }
    }
    setCloudDisplayLastError(error.c_str());
  }
  else
  {
    String error = http.errorToString(status);
    setCloudDisplayLastError(error.c_str());
  }

  http.end();
  stopCloudClients(secureClient, plainClient);
  bool stillPending;
  portENTER_CRITICAL(&displaySettingsMux);
  stillPending = displaySettings.pendingCloudUpdate;
  portEXIT_CRITICAL(&displaySettingsMux);
  if (displaySyncSucceeded)
  {
    cloudDisplayConsecutiveFailures = 0;
    nextCloudDisplaySyncMs = millis() +
      (stillPending && cloudDisplayApiReady ? 1000UL :
        (cloudDisplayApiReady ? CLOUD_DISPLAY_PULL_INTERVAL_MS : CLOUD_BOOTSTRAP_RETRY_MS));
  }
  else
  {
    // A pending local update used to retry every second even after an HTTP error. When
    // migration 033 was missing, that produced a continuous HTTP 400/TLS loop which
    // starved snapshot uploads until the 512-row history queue filled. Back off failures
    // independently of pending state; the fast 1s follow-up is only for successful writes
    // where a newer local touch arrived while the request was in flight.
    if (cloudDisplayConsecutiveFailures < 0xFFFF)
    {
      cloudDisplayConsecutiveFailures++;
    }
    uint32_t backoffMs = CLOUD_DISPLAY_PULL_INTERVAL_MS;
    for (uint16_t i = 1;
         i < cloudDisplayConsecutiveFailures && backoffMs < CLOUD_DISPLAY_FAILURE_BACKOFF_MAX_MS;
         i++)
    {
      backoffMs *= 2;
    }
    if (backoffMs > CLOUD_DISPLAY_FAILURE_BACKOFF_MAX_MS)
    {
      backoffMs = CLOUD_DISPLAY_FAILURE_BACKOFF_MAX_MS;
    }
    nextCloudDisplaySyncMs = millis() + backoffMs;
  }
}

// Pulls the self-learned per-sensor moisture range + watering schedule (see
// docs/MOISTURE_SENSOR_OSCILLATOR_REPORT.md and migration 017) on the same throttled
// pull pattern as runCloudConfigPull above, just far less frequently since this data
// changes slowly. Cached in autoCal[] and reused by both the physical display and the
// browser (via sensorDataJson()'s "autoCal" field) - neither needs its own cloud
// round-trip for this.
void runCloudAutoCalPull(uint32_t now)
{
  if (!cloudEnabled || cloudUploadUrl[0] == '\0' || cloudApiToken[0] == '\0')
  {
    nextCloudAutoCalPullMs = 0;
    return;
  }

  if (nextCloudAutoCalPullMs == 0)
  {
    // The scheduler already supplied a paced network slot. Do the boot-time restore now
    // instead of consuming that slot merely to arm another ten-second timer.
    nextCloudAutoCalPullMs = now;
  }

  if ((int32_t)(now - nextCloudAutoCalPullMs) < 0)
  {
    return;
  }

  wifiStationConnected = hasUsableStationConnection();
  if (!wifiStationConnected)
  {
    nextCloudAutoCalPullMs = now + 10000UL;
    return;
  }

  uint32_t freeHeapBeforeAutoCalPull = ESP.getFreeHeap();
  if (freeHeapBeforeAutoCalPull < minFreeHeapEverBytes) minFreeHeapEverBytes = freeHeapBeforeAutoCalPull;
  if (freeHeapBeforeAutoCalPull < CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES)
  {
    nextCloudAutoCalPullMs = now + CLOUD_LOW_HEAP_RETRY_MS;
    return;
  }

  const bool isHttps = strncmp(cloudUploadUrl, "https://", 8) == 0;
  const bool isHttp = strncmp(cloudUploadUrl, "http://", 7) == 0;
  if (!isHttps && !isHttp)
  {
    nextCloudAutoCalPullMs = now + CLOUD_AUTOCAL_PULL_INTERVAL_MS;
    return;
  }

  String autoCalUrl = cloudUploadUrl;
  autoCalUrl += autoCalUrl.indexOf('?') >= 0 ? "&" : "?";
  // region=1: the cloud's water-now region in place of the range learned from where the last
  // waterings happened (migration 041, region.ts). It answers in the same field names.
  autoCalUrl += "autocal=1&region=1&localWater=1&receiverId=";
  autoCalUrl += receiverId;

  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  HTTPClient http;
  bool began = false;
  if (isHttps)
  {
    secureClient.setCACert(TREEBEARD_TRUSTED_ROOT_CA_PEM);
    began = http.begin(secureClient, autoCalUrl);
  }
  else
  {
    began = http.begin(plainClient, autoCalUrl);
  }

  if (!began)
  {
    stopCloudClients(secureClient, plainClient);
    nextCloudAutoCalPullMs = now + CLOUD_AUTOCAL_RETRY_MS;
    return;
  }

  http.setTimeout(8000);
  String auth = "Bearer ";
  auth += cloudApiToken;
  http.addHeader("Authorization", auth);

  bool pullSucceeded = false;
  int status = http.GET();
  if (status >= 200 && status < 300)
  {
    String response = http.getString();
    DynamicJsonDocument responseDoc(4096);
    DeserializationError error = deserializeJson(responseDoc, response);
    if (!error && (responseDoc["ok"] | false))
    {
      // Publish one complete response. Starting from defaults prevents a sensor removed from
      // the cloud response from retaining a stale learned range forever.
      AutoCalState refreshed[MAX_SENSOR_ID + 1];
      JsonArray sensorsArray = responseDoc["sensors"].as<JsonArray>();
      for (JsonObject sensorRow : sensorsArray)
      {
        uint16_t sensorId = sensorRow["sensorId"] | 0;
        if (sensorId == 0 || sensorId > MAX_SENSOR_ID)
        {
          continue;
        }
        AutoCalState learned;
        learned.ready = sensorRow["ready"] | false;
        learned.dryBound = sensorRow["dryBound"] | 0;
        learned.wetBound = sensorRow["wetBound"] | 0;
        learned.daysSinceLastWatering = sensorRow["daysSinceLastWatering"] | -1.0f;
        learned.lastWateredAtMs = sensorRow["lastWateredAtMs"] | -1.0;
        learned.pulledAtMillis = max(1UL, (unsigned long)millis());
        learned.dryBoundTrendingLower = sensorRow["dryBoundTrendingLower"] | false;
        learned.region = sensorRow["region"] | false;
        learned.uncertain = sensorRow["uncertain"] | false;
        learned.outOfSoil = sensorRow["outOfSoil"] | false;
        learned.soonerThanUsual = sensorRow["soonerThanUsual"] | false;
        // 2026-12-08: the MSV4 probe's air Cd the cloud's slope rule used, kept for the receiver's
        // own copy of the rule (SlopeLocal.h) for when the cloud is gone.
        const float airCdPf = sensorRow["airCdPf"] | 0.0f;
        if (airCdPf > 0) slopeLocalSetStoredCdAir((uint8_t)sensorId, airCdPf);
        slopeRequestReset((uint8_t)sensorId, sensorRow["resetAt"] | 0UL);
        if (learned.ready &&
            (learned.dryBound < 0 || learned.wetBound <= learned.dryBound || learned.wetBound > 65535))
        {
          learned.ready = false;
        }
        refreshed[sensorId] = learned;
      }
      portENTER_CRITICAL(&autoCalMux);
      for (uint8_t sensorId = 1; sensorId <= MAX_SENSOR_ID; sensorId++)
      {
        autoCal[sensorId] = refreshed[sensorId];
      }
      portEXIT_CRITICAL(&autoCalMux);
      saveAutoCalCache();
      // Ensure cached PlantArtSlot bounds/text switch back to percent without waiting for
      // the next probe packet to happen to dirty the display.
      sensorDataDirty = true;
      pullSucceeded = true;
      Serial.println("[Treebeard cloud] auto-calibration updated");
    }
  }

  http.end();
  stopCloudClients(secureClient, plainClient);
  nextCloudAutoCalPullMs = millis() +
      (pullSucceeded ? CLOUD_AUTOCAL_PULL_INTERVAL_MS : CLOUD_AUTOCAL_RETRY_MS);
}

// Splits "https://host[:port]/path" into host and port for the pre-connect in
// runCloudSnapshotUploader() below. Deliberately minimal: the cloud upload URL is a plain
// Supabase hostname, so userinfo ("user@host") and IPv6 literals are rejected rather than
// parsed wrongly - a false return simply skips the pre-connect and lets HTTPClient::POST()
// do its own connect exactly as before.
bool parseCloudUrlHostPort(const char* url, char* hostOut, size_t hostCap, uint16_t& portOut)
{
  if (url == nullptr || hostOut == nullptr || hostCap == 0)
  {
    return false;
  }
  const char* schemeEnd = strstr(url, "://");
  if (schemeEnd == nullptr)
  {
    return false;
  }
  const bool isHttpsUrl = strncmp(url, "https://", 8) == 0;
  const char* hostStart = schemeEnd + 3;
  const char* pathStart = strchr(hostStart, '/');
  const char* hostEnd = (pathStart != nullptr) ? pathStart : (hostStart + strlen(hostStart));
  if (memchr(hostStart, '@', (size_t)(hostEnd - hostStart)) != nullptr || *hostStart == '[')
  {
    return false;
  }
  const char* colon = (const char*)memchr(hostStart, ':', (size_t)(hostEnd - hostStart));
  const char* nameEnd = (colon != nullptr) ? colon : hostEnd;
  const size_t nameLen = (size_t)(nameEnd - hostStart);
  if (nameLen == 0 || nameLen >= hostCap)
  {
    return false;
  }
  memcpy(hostOut, hostStart, nameLen);
  hostOut[nameLen] = '\0';
  uint16_t port = isHttpsUrl ? 443 : 80;
  if (colon != nullptr)
  {
    const long parsed = strtol(colon + 1, nullptr, 10);
    if (parsed <= 0 || parsed > 65535)
    {
      return false;
    }
    port = (uint16_t)parsed;
  }
  portOut = port;
  return true;
}

// Exponential backoff on consecutive failures (2026-08-23): the fixed 17s retry alone let a bad
// patch retry fast enough to compound the same heap pressure that caused it in the first place
// (observed 7+ failures in a row, 17s apart, before this was added). Doubles per additional
// failure, capped at CLOUD_UPLOAD_BACKOFF_MAX_MS, resets to the base interval the moment an
// upload succeeds again. Shared by the TLS pre-connect failure path and the post-POST failure
// path so both escalate identically.
uint32_t noteCloudUploadFailureAndGetBackoffMs()
{
  if (cloudConsecutiveUploadFailures < 0xFFFF)
  {
    cloudConsecutiveUploadFailures++;
  }
  uint32_t backoffMs = max(HISTORY_UPLOAD_RETRY_MS, CLOUD_MIN_UPLOAD_SPACING_MS);
  for (uint16_t i = 1; i < cloudConsecutiveUploadFailures && backoffMs < CLOUD_UPLOAD_BACKOFF_MAX_MS; i++)
  {
    backoffMs *= 2;
  }
  if (backoffMs > CLOUD_UPLOAD_BACKOFF_MAX_MS)
  {
    backoffMs = CLOUD_UPLOAD_BACKOFF_MAX_MS;
  }
  return backoffMs;
}

void runCloudSnapshotUploader(uint32_t now)
{
  if (!cloudEnabled || cloudUploadUrl[0] == '\0')
  {
    nextCloudSyncMs = 0;
    return;
  }

  if (nextCloudSyncMs == 0)
  {
    nextCloudSyncMs = now + 5000UL;
    return;
  }

  // Backlog-triggered nudge: if the history queue just transitioned from empty to
  // non-empty while the uploader was idle waiting out the full syncIntervalSeconds
  // interval, pull the next attempt forward so a freshly-queued reading does not sit
  // for up to five minutes. Never nudge sooner than CLOUD_MIN_UPLOAD_SPACING_MS after
  // the previous attempt started, so this cannot recreate the removed packet-triggered
  // fast path.
  static bool historyQueueWasEmptyLastCheck = true;
  size_t pendingHistoryNow = queuedHistoryCount();
  if (pendingHistoryNow > 0 && historyQueueWasEmptyLastCheck)
  {
    uint32_t earliestAllowedMs = (cloudLastAttemptMs == 0)
                                      ? now
                                      : cloudLastAttemptMs + CLOUD_MIN_UPLOAD_SPACING_MS;
    uint32_t nudgedTargetMs = ((int32_t)(now - earliestAllowedMs) > 0) ? now : earliestAllowedMs;
    if ((int32_t)(nextCloudSyncMs - nudgedTargetMs) > 0)
    {
      nextCloudSyncMs = nudgedTargetMs;
    }
  }
  historyQueueWasEmptyLastCheck = (pendingHistoryNow == 0);

  if ((int32_t)(now - nextCloudSyncMs) < 0)
  {
    return;
  }

  // This is the authoritative upload-attempt floor. Retry branches may choose an earlier
  // diagnostic re-check, but none may build another payload or touch the TLS client until
  // a full minute has elapsed since the previous attempt began.
  if (cloudLastAttemptMs != 0 &&
      (uint32_t)(now - cloudLastAttemptMs) < CLOUD_MIN_UPLOAD_SPACING_MS)
  {
    nextCloudSyncMs = cloudLastAttemptMs + CLOUD_MIN_UPLOAD_SPACING_MS;
    return;
  }

  wifiStationConnected = hasUsableStationConnection();
  if (!wifiStationConnected)
  {
    setCloudLastError("waiting for station WiFi");
    nextCloudSyncMs = now + 10000UL;
    return;
  }

  uint32_t freeHeapBeforeAttempt = ESP.getFreeHeap();
  if (freeHeapBeforeAttempt < minFreeHeapEverBytes) minFreeHeapEverBytes = freeHeapBeforeAttempt;
  if (freeHeapBeforeAttempt < CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES)
  {
    setCloudLastError("skipped: low heap");
    nextCloudSyncMs = now + CLOUD_LOW_HEAP_RETRY_MS;
    return;
  }

  const bool isHttps = strncmp(cloudUploadUrl, "https://", 8) == 0;
  const bool isHttp = strncmp(cloudUploadUrl, "http://", 7) == 0;
  if (!isHttps && !isHttp)
  {
    cloudLastAttemptMs = now;
    cloudLastHttpStatus = 0;
    setCloudLastError("uploadUrl must start with http:// or https://");
    nextCloudSyncMs = now + cloudSyncIntervalSeconds * 1000UL;
    return;
  }

  Serial.print("[Treebeard cloud] uploading snapshot to ");
  Serial.println(cloudUploadUrl);

  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  HTTPClient http;
  bool began = false;
  if (isHttps)
  {
    secureClient.setCACert(TREEBEARD_TRUSTED_ROOT_CA_PEM);
    began = http.begin(secureClient, cloudUploadUrl);
  }
  else
  {
    began = http.begin(plainClient, cloudUploadUrl);
  }

  cloudLastAttemptMs = now;
  cloudLastHttpStatus = 0;
  if (!began)
  {
    // Defensive cleanup even on this early-exit path: a TLS connect attempt that fails
    // before http.begin() itself returns true has still been observed to leave real heap
    // unrecovered (see CLOUD_UPLOAD_MIN_SAFE_HEAP_BYTES above) - explicit stop() rather
    // than relying solely on these stack objects' destructors, which is the standard
    // mitigation for this class of ESP32 WiFiClientSecure behavior.
    stopCloudClients(secureClient, plainClient);
    setCloudLastError("could not start HTTP client");
    nextCloudSyncMs = now + cloudSyncIntervalSeconds * 1000UL;
    return;
  }

  http.setTimeout(8000);
  http.addHeader("Content-Type", "application/json");
  if (cloudApiToken[0] != '\0')
  {
    String auth = "Bearer ";
    auth += cloudApiToken;
    http.addHeader("Authorization", auth);
  }

  // Heap telemetry (2026-08-23, diagnostic only): this is the single largest, most
  // frequent allocation burst on the whole receiver - a fresh TLS session plus the
  // snapshot/history JSON payload, every cloudSyncIntervalSeconds. Bracketing it lets
  // /device show whether free heap is actually trending down around cloud activity,
  // instead of guessing from the reboot symptom alone.
  uint32_t heapBeforeUpload = ESP.getFreeHeap();
  if (heapBeforeUpload < minFreeHeapEverBytes) minFreeHeapEverBytes = heapBeforeUpload;
  setCloudCheckpoint("snapshot upload: building payload");

  PendingHistoryReading historyBatch[HISTORY_UPLOAD_BATCH_SIZE];
  if (nextCloudFullSnapshotMs == 0)
  {
    nextCloudFullSnapshotMs = now + CLOUD_FULL_SNAPSHOT_INTERVAL_MS;
  }
  const bool periodicFullSnapshotDue = (int32_t)(now - nextCloudFullSnapshotMs) >= 0;
  size_t historyCount = periodicFullSnapshotDue
      ? 0
      : copyHistoryUploadBatch(historyBatch, HISTORY_UPLOAD_BATCH_SIZE);
  const bool sendingFullSnapshot = periodicFullSnapshotDue || historyCount == 0;
  if (periodicFullSnapshotDue)
  {
    // A full-state refresh is useful but replaceable. Whether this attempt succeeds or not,
    // do not let its larger JSON document preempt compact history recovery again next minute.
    nextCloudFullSnapshotMs = now + CLOUD_FULL_SNAPSHOT_INTERVAL_MS;
  }

  // 2026-08-30: re-check the contiguous-block guard here, not just at the top of this
  // function. copyHistoryUploadBatch() above only reads the queue (see its own definition) -
  // it does not dequeue anything, so returning here leaves the queued history rows completely
  // untouched for the next attempt.
  if (!cloudHeapHasContiguousRoomForTls())
  {
    http.end();
    stopCloudClients(secureClient, plainClient);
    setCloudLastError("skipped: low heap before TLS connect");
    nextCloudSyncMs = now + CLOUD_LOW_HEAP_RETRY_MS;
    return;
  }

  // 2026-08-31 ROOT-CAUSE FIX. The intermittent "connection refused" failures were never
  // network failures: they were mbedtls_ssl_setup() returning MBEDTLS_ERR_SSL_ALLOC_FAILED
  // (-0x7F00 = -32512), i.e. it could not obtain its large *contiguous* SSL record buffers.
  // The old order built the ~10KB history-batch String FIRST and connected inside POST()
  // afterwards, so the payload carved up the largest free block (measured ceiling on this
  // board: ~32.7KB contiguous internal, with PSRAM disabled) right before mbedTLS needed it.
  // Connecting first lets TLS take its buffers from the least-fragmented heap, and the
  // payload is then serialized into whatever remains. HTTPClient::connect() returns early
  // when the client is already connected, so POST() below reuses this exact connection.
  // Full writeup: DisplayCenter/docs/RECEIVER_CLOUD_UPLOAD_CONNECTION_REFUSED_2026-08-31.md
  setCloudCheckpoint("snapshot upload: connecting");
  beginCloudRadioSlot();
  if (isHttps)
  {
    char cloudHost[128];
    uint16_t cloudPort = 443;
    const bool parsedCloudEndpoint =
        parseCloudUrlHostPort(cloudUploadUrl, cloudHost, sizeof(cloudHost), cloudPort);
    if (!parsedCloudEndpoint || secureClient.connect(cloudHost, cloudPort, 8000) != 1)
    {
      // Report the real reason rather than POST()'s generic "connection refused". Rows stay
      // queued (nothing was dequeued above), so this is a clean retry.
      char tlsErrorText[48];
      const int tlsErrorCode =
          parsedCloudEndpoint ? secureClient.lastError(tlsErrorText, sizeof(tlsErrorText)) : 0;
      endCloudRadioSlot();
      http.end();
      stopCloudClients(secureClient, plainClient);
      cloudLastTlsErrorCode = tlsErrorCode;
      cloudLastTlsFailAtMs = millis();
      cloudLastTlsFailLargestBlockBytes =
          heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
      cloudLastTlsFailFreeHeapBytes = ESP.getFreeHeap();
      cloudTlsConnectFailuresThisBoot++;
      char error[sizeof(cloudLastError)];
      if (!parsedCloudEndpoint)
      {
        strlcpy(error, "TLS connect failed (pre-connect): bad upload URL", sizeof(error));
      }
      else
      {
        snprintf(error, sizeof(error), "TLS connect failed (pre-connect): code %d, largest block %lu",
                 tlsErrorCode, (unsigned long)cloudLastTlsFailLargestBlockBytes);
      }
      setCloudLastError(error);
      Serial.print("[Treebeard cloud] upload failed: TLS pre-connect code ");
      Serial.println(tlsErrorCode);
      nextCloudSyncMs = millis() + noteCloudUploadFailureAndGetBackoffMs();
      return;
    }
  }

  setCloudCheckpoint("snapshot upload: posting");
  size_t payloadBytes = 0;
  int status = 0;
  int postErrno = 0;
  // 2026-08-31 diagnostic: NetworkClientSecure collapses socket()/connect()/select()/
  // getsockopt() failures to a bare -1 before mbedTLS runs, which is why lastError() was
  // already ruled useless here - but lwIP still sets the thread's errno on the call that
  // actually failed. Cleared first so a stale value can't be misread, and captured before
  // endCloudRadioSlot() or any other call can clobber it. This is the only thing that can
  // separate a real ECONNREFUSED from resource exhaustion (ENOMEM/ENOBUFS/EADDRNOTAVAIL).
  if (sendingFullSnapshot)
  {
    String payload = snapshotJsonWithHistory(nullptr, 0);
    if (payload.length() == 0)
    {
      endCloudRadioSlot();
      http.end();
      stopCloudClients(secureClient, plainClient);
      setCloudLastError("could not serialize full snapshot");
      nextCloudSyncMs = millis() + HISTORY_UPLOAD_RETRY_MS;
      return;
    }
    payloadBytes = payload.length();
    errno = 0;
    status = http.POST(payload);
    postErrno = errno;
  }
  else
  {
    // TLS is already holding its contiguous record buffers. Build only the small latest-value
    // prefix, then let HTTPClient pull one reusable history-row chunk at a time. Batch capacity
    // can therefore exceed the arrival rate without recreating the pre-TLS allocation failure.
    const uint32_t serializedAtMs = millis();
    String prefix = historyOutboxPrefixJson(serializedAtMs);
    HistoryOutboxStream payloadStream(prefix, historyBatch, historyCount, serializedAtMs);
    if (!payloadStream.valid())
    {
      endCloudRadioSlot();
      http.end();
      stopCloudClients(secureClient, plainClient);
      setCloudLastError("could not initialize streaming history payload");
      nextCloudSyncMs = millis() + HISTORY_UPLOAD_RETRY_MS;
      return;
    }
    payloadBytes = payloadStream.contentLength();
    errno = 0;
    status = http.sendRequest("POST", &payloadStream, payloadBytes);
    postErrno = errno;
  }
  endCloudRadioSlot();
  uint32_t heapAfterUpload = ESP.getFreeHeap();
  if (heapAfterUpload < minFreeHeapEverBytes) minFreeHeapEverBytes = heapAfterUpload;
  lastCloudUploadFreeHeapBeforeBytes = heapBeforeUpload;
  lastCloudUploadFreeHeapAfterBytes = heapAfterUpload;
  setCloudCheckpoint("snapshot upload: posted");
  cloudLastHttpStatus = status;
  bool uploadAccepted = status >= 200 && status < 300;
  size_t historyAccepted = historyCount == 0 ? 0 : SIZE_MAX;
  if (uploadAccepted)
  {
    String responseBody = http.getString();
    StaticJsonDocument<384> responseDoc;
    DeserializationError responseError = deserializeJson(responseDoc, responseBody);
    if (!responseError)
    {
      uint64_t serverTimeMs = responseDoc["serverTimeMs"] | 0ULL;
      if (serverTimeMs != 0)
      {
        portENTER_CRITICAL(&historyQueueMux);
        cloudTimeAnchorEpochMs = serverTimeMs;
        cloudTimeAnchorMillis = millis();
        portEXIT_CRITICAL(&historyQueueMux);
        setLiveClock(serverTimeMs, ClockSource::Cloud);
      }
    }

    if (historyCount > 0)
    {
      int accepted = responseError ? -1 : (responseDoc["historyAccepted"] | -1);
      if (accepted < 0 || (size_t)accepted != historyCount)
      {
        uploadAccepted = false;
        setCloudLastError("history batch was not fully acknowledged");
        Serial.print("[Treebeard cloud] history acknowledgement mismatch: sent=");
        Serial.print(historyCount);
        Serial.print(" accepted=");
        Serial.println(accepted);
      }
      else
      {
        historyAccepted = (size_t)accepted;
      }
    }
  }

  if (uploadAccepted)
  {
    size_t removed = acknowledgeHistoryUploadBatch(historyBatch, historyAccepted);
    if (removed != historyAccepted)
    {
      uploadAccepted = false;
      setCloudLastError("history queue acknowledgement race");
      Serial.print("[Treebeard cloud] queue acknowledgement mismatch: accepted=");
      Serial.print(historyAccepted);
      Serial.print(" removed=");
      Serial.println(removed);
    }
  }

  if (uploadAccepted)
  {
    cloudConsecutiveUploadFailures = 0;
    cloudLastSuccessMs = millis();
    setCloudLastError("");
    Serial.print("[Treebeard cloud] upload ok: HTTP ");
    Serial.print(status);
    Serial.print(sendingFullSnapshot ? " full" : " compact");
    Serial.print(" history=");
    Serial.print(historyAccepted);
    Serial.print(" queued=");
    Serial.println(queuedHistoryCount());
  }
  else if (status > 0)
  {
    // Preserve the more specific acknowledgement/queue error set above for a 2xx
    // response. Non-2xx responses still report their HTTP status as before.
    if (!(status >= 200 && status < 300))
    {
      String error = "HTTP ";
      error += status;
      setCloudLastError(error.c_str());
      Serial.print("[Treebeard cloud] upload failed: HTTP ");
      Serial.println(status);
    }
  }
  else
  {
    String error = http.errorToString(status);
    setCloudLastError(error.c_str());
    Serial.print("[Treebeard cloud] upload failed: ");
    Serial.println(error);
  }

#if TREEBEARD_ENABLE_BLE
  // 2026-08-31 diagnostic - correlate this attempt's outcome (above) against whether BLE was
  // actually mid-scan when beginCloudRadioSlot() ran for it - see lastRadioSlotWasScanning's
  // own comment (declared alongside cloudRadioExclusive).
  Serial.print("[Treebeard cloud] radio slot: wasScanning=");
  Serial.print(lastRadioSlotWasScanning);
  Serial.print(" stopCallMs=");
  Serial.print(lastRadioSlotStopCallMs);
  Serial.print(" stillScanningAfterSettle=");
  Serial.println(lastRadioSlotStillScanningAfterSettle);
#endif

  // Latest outage-spill journal write. Healthy uploads acknowledge RTC staging directly, so
  // this timestamp should not advance periodically while WiFi and the backend are available.
  Serial.print("[Treebeard cloud] journal write: durationMs=");
  Serial.print(lastJournalWriteDurationMs);
  Serial.print(" records=");
  Serial.print(lastJournalWriteRecords);
  Serial.print(" compacted=");
  Serial.print(lastJournalCompactedThisWrite);
  Serial.print(" compactDurationMs=");
  Serial.print(lastJournalCompactedThisWrite ? lastJournalCompactDurationMs : 0);
  // RSSI is a read-only register read, not a network op - safe to log per-attempt without
  // adding a competing DNS/TCP operation. Tests the separate, also-untested "RF margin"
  // possibility from this doc's "genuinely left untested" list at the same time.
  Serial.print(" staRssi=");
  Serial.println(wifiStationConnected ? WiFi.RSSI() : 0);

  // 2026-08-31 diagnostic - see postErrno's capture site above. payloadBytes is logged
  // alongside it because the first capture hinted (2/2, small n) that the larger 32-row
  // compact batches fail while smaller full snapshots do not.
  Serial.print("[Treebeard cloud] transport: postErrno=");
  Serial.print(postErrno);
  Serial.print(" payloadBytes=");
  Serial.print(payloadBytes);
  Serial.print(" fullSnapshot=");
  Serial.println(sendingFullSnapshot);

  http.end();
  stopCloudClients(secureClient, plainClient);
  size_t remainingHistory = queuedHistoryCount();
  if (!uploadAccepted)
  {
    nextCloudSyncMs = millis() + noteCloudUploadFailureAndGetBackoffMs();
  }
  else if (remainingHistory > 0)
  {
    // Never turn a backlog into a TLS burst. A streamed 96-row batch at the minimum
    // 60-second cadence is four times the measured multi-sensor arrival rate while leaving
    // BLE the radio and heap headroom it needs between uploads.
    nextCloudSyncMs = millis() + max(cloudSyncIntervalSeconds * 1000UL,
                                     CLOUD_MIN_UPLOAD_SPACING_MS);
  }
  else
  {
    nextCloudSyncMs = millis() + cloudSyncIntervalSeconds * 1000UL;
  }
}

// 2026-10-14: see CLOUD_STALL_RESTART_AFTER_MS. Runs at the end of a cloud-task iteration, so no
// TLS session or journal write of this task is in flight. Keyed on the last SUCCESS rather than on
// cloudConsecutiveUploadFailures, because a low-heap skip returns without counting as a failure.
// wifiLastConnectedMs moves only on a (re)connect, so a WiFi outage is left to
// maintainWifiConnection() and never triggers this.
// 2026-12-11 review: only a snapshot upload stamps cloudLastSuccessMs, and uploads run once per
// cloudSyncIntervalSeconds (60..86400 s, set from the cloud). A fixed 30 min threshold therefore
// restarted a healthy receiver whose interval was 30 min or longer. The stall threshold is now three
// whole intervals, never under the original 30 min.
uint32_t cloudStallRestartAfterMs()
{
  const uint32_t intervals = cloudSyncIntervalSeconds * 3UL * 1000UL;  // <= 259,200,000 at 86400 s
  return intervals > CLOUD_STALL_RESTART_AFTER_MS ? intervals : CLOUD_STALL_RESTART_AFTER_MS;
}

void serviceCloudStallRestart(uint32_t now)
{
  if (!cloudEnabled || cloudUploadUrl[0] == '\0')
  {
    return;
  }
  if (!wifiStationConnected || wifiSetupPortalActive || wifiLocalOnly)
  {
    return;
  }
  const uint32_t stallAfterMs = cloudStallRestartAfterMs();
  if ((uint32_t)(now - cloudLastSuccessMs) < stallAfterMs ||
      (uint32_t)(now - wifiLastConnectedMs) < stallAfterMs)
  {
    return;
  }
  if (bootWasCloudStallRestart && now < CLOUD_STALL_RESTART_SPACING_MS)
  {
    return;
  }
  Serial.print("[Treebeard cloud] no successful upload for ");
  Serial.print((now - cloudLastSuccessMs) / 60000UL);
  Serial.print(" min with WiFi up (last TLS code ");
  Serial.print(cloudLastTlsErrorCode);
  Serial.println("); restarting");
  Serial.flush();
  setCloudCheckpoint("cloud task: stall restart");
  rtcCloudStallRestartMagic = CLOUD_STALL_RESTART_MAGIC;
  strlcpy(rtcCloudStallError, cloudLastError, sizeof(rtcCloudStallError));
  intentionalRestartPending = true;
  delay(50);
  ESP.restart();
}

// Runs the five cloud network calls (bootstrap, display settings, config pull,
// auto-cal pull, snapshot
// upload) on their own task instead of inline in loop(), mirroring bleScanTask above -
// the same pattern that already fixed BLE scanning contention with rendering/WebServer.
// Each of these does a blocking HTTPClient/WiFiClientSecure call (fresh TLS handshake
// every time, no session reuse) capped at an 8s timeout, but observed taking ~1.6-2.1s
// even on success. Running them inline in loop() meant the shared render/WebServer loop
// was blocked for that long on every one of these calls - the config pull alone fires
// periodically (CLOUD_CONFIG_PULL_INTERVAL_MS), which was frequent enough on its own to
// read as "periodic freezes" even with a perfectly calm probe (see 2026-07-26 chat log).
// Pinned to core 0, same as bleScanTask, leaving core 1 free for rendering/WebServer.
// bleScanTask runs one priority level higher, preventing this task's blocking TLS work from
// delaying scan-window scheduling. Packet reception no longer accelerates snapshot uploads.
//
// Shared sensor and auto-calibration records are copied/published under sensorsMux and
// autoCalMux respectively. Other small connectivity/config flags remain single-word
// volatile values. applyCloudUiConfig() cannot rewrite artSlots[] out
// from under a mid-render read: that function only writes
// ui.json to LittleFS and sets displayDirty, and renderUi() (which owns rebuilding
// artSlots[] from that file) only ever runs from the main loop, so this task never
// touches artSlots[] directly.
void cloudSyncTask(void* parameter)
{
  (void)parameter;
  for (;;)
  {
    uint32_t now = millis();
    setCloudCheckpoint("cloud task: iteration start");
    // Spill RTC staging to the power-safe journal only when age/capacity thresholds say an
    // outage is developing. Healthy uploads acknowledge RTC rows directly and never enter
    // this flash-writing path.
    serviceHistoryJournal();
    // Checkpoint EMA and partial-fit state every 15 minutes, and accepted fits/epoch resets
    // immediately. Keep all LittleFS work out of the BLE callback.
    serviceTemperatureCompensationPersistence();
    if (wifiStationConnected && (int32_t)(now - nextCloudNetworkSlotMs) >= 0)
    {
      const auto due = [now](uint32_t deadline) {
        return deadline == 0 || (int32_t)(now - deadline) >= 0;
      };
      const bool bootstrapNeeded = strlen(TREEBEARD_CLOUD_BOOTSTRAP_URL) > 0 &&
                                   (cloudUploadUrl[0] == '\0' || cloudApiToken[0] == '\0');
      const size_t historyQueued = queuedHistoryCount();
      // A non-empty queue is normal on a receiver continuously hearing probes and must not
      // starve state pulls. Reserve every network slot for recovery only when the durable
      // outbox is genuinely endangered; below that threshold, paced uploads have far more
      // drain capacity (96/min) than measured ingress (~24/min).
      const bool historyEmergency =
          historyQueued >= (HISTORY_QUEUE_CAPACITY * 3U) / 4U;
      bool usedNetworkSlot = false;

      // Exactly one potentially-blocking connection is selected per lane slot. Bootstrap is
      // first when credentials are absent; otherwise history keeps its due-time priority.
      // Auto-cal comes before cosmetic/config state so learned percentages return promptly
      // after boot, without ever launching multiple TLS sessions in one task iteration.
      if (bootstrapNeeded && due(nextCloudBootstrapMs))
      {
        runCloudBootstrap(now);
        usedNetworkSlot = true;
      }
      else if (cloudEnabled && due(nextCloudSyncMs))
      {
        runCloudSnapshotUploader(now);
        usedNetworkSlot = true;
      }
      else if (!historyEmergency && cloudEnabled && due(nextCloudAutoCalPullMs))
      {
        runCloudAutoCalPull(now);
        usedNetworkSlot = true;
      }
      else if (!historyEmergency && cloudEnabled && due(nextCloudDisplaySyncMs))
      {
        runCloudDisplaySettings(now);
        usedNetworkSlot = true;
      }
      else if (!historyEmergency && cloudEnabled && due(nextCloudConfigPullMs))
      {
        runCloudConfigPull(now);
        usedNetworkSlot = true;
      }

      if (usedNetworkSlot)
      {
        nextCloudNetworkSlotMs = millis() + CLOUD_NETWORK_MIN_GAP_MS;
      }
      else if (historyEmergency)
      {
        setCloudCheckpoint("cloud task: history recovery priority");
      }
    }
    setCloudCheckpoint("cloud task: iteration done");
    serviceCloudStallRestart(millis());
    serviceBleScanHeap();
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
#endif
