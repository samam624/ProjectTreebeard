// Who this receiver is to the cloud: its id from the chip, a secret made once, and the code that claims it.
#pragma once

char receiverId[20] = "";
char receiverSecret[33] = "";
char receiverClaimCode[10] = "";

void randomHex(char* output, size_t outputLen)
{
  static const char hex[] = "0123456789ABCDEF";
  if (outputLen == 0)
  {
    return;
  }

  for (size_t i = 0; i + 1 < outputLen; i++)
  {
    if ((i % 8) == 0)
    {
      randomSeed(esp_random());
    }
    output[i] = hex[random(0, 16)];
  }
  output[outputLen - 1] = '\0';
}

void generateClaimCode(char* output, size_t outputLen)
{
  static const char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
  if (outputLen < 10)
  {
    return;
  }

  for (uint8_t i = 0; i < 9; i++)
  {
    output[i] = (i == 4) ? '-' : alphabet[random(0, (int)strlen(alphabet))];
  }
  output[9] = '\0';
}

bool writeDeviceIdentity()
{
  StaticJsonDocument<256> doc;
  doc["receiverId"] = receiverId;
  doc["receiverSecret"] = receiverSecret;
  doc["claimCode"] = receiverClaimCode;

  return writeJsonFileAtomically(DEVICE_CONFIG_PATH, doc);
}

bool loadDeviceIdentity()
{
  receiverId[0] = '\0';
  receiverSecret[0] = '\0';
  receiverClaimCode[0] = '\0';

  if (LittleFS.exists(DEVICE_CONFIG_PATH))
  {
    File file = LittleFS.open(DEVICE_CONFIG_PATH, "r");
    if (file)
    {
      StaticJsonDocument<256> doc;
      DeserializationError error = deserializeJson(doc, file);
      file.close();

      const char* id = doc["receiverId"] | "";
      const char* secret = doc["receiverSecret"] | "";
      const char* claimCode = doc["claimCode"] | "";
      if (!error && id[0] != '\0' && secret[0] != '\0' && claimCode[0] != '\0')
      {
        strlcpy(receiverId, id, sizeof(receiverId));
        strlcpy(receiverSecret, secret, sizeof(receiverSecret));
        strlcpy(receiverClaimCode, claimCode, sizeof(receiverClaimCode));
        return true;
      }
    }
  }

  uint64_t mac = ESP.getEfuseMac();
  snprintf(receiverId, sizeof(receiverId), "MSV2%012llX", (unsigned long long)(mac & 0xFFFFFFFFFFFFULL));
  randomHex(receiverSecret, sizeof(receiverSecret));
  generateClaimCode(receiverClaimCode, sizeof(receiverClaimCode));
  return writeDeviceIdentity();
}
