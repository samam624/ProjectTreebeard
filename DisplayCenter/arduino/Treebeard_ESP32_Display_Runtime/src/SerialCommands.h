// Commands typed on the USB serial port.
#pragma once

// USB-serial bench commands (see handleSerialCommand()). Serial only, so nothing on the network
// can reach them.
char serialCommandBuffer[48];
uint8_t serialCommandLength = 0;

//   flip on | flip off      local screen flip, same as the overlay / setup-screen button
//   ble-beacon <1-600>      advertise "MSV2-DISPLAY" for that many seconds
void handleSerialCommand(const char* line)
{
  if (strcmp(line, "flip on") == 0 || strcmp(line, "flip off") == 0)
  {
    setDisplayFlippedLocal(strcmp(line, "flip on") == 0);
    Serial.print("[Treebeard cmd] flipped=");
    Serial.println(displayFlipped ? "true" : "false");
    return;
  }
  if (strncmp(line, "ble-beacon", 10) == 0)
  {
    long seconds = atol(line + 10);
    if (seconds < 1 || seconds > 600)
    {
      Serial.println("[Treebeard cmd] usage: ble-beacon <1-600>");
      return;
    }
    startRssiBeacon((uint32_t)seconds);
    return;
  }
  Serial.println("[Treebeard cmd] unknown; commands: flip on | flip off | ble-beacon <1-600>");
}

void serviceSerialCommands()
{
  while (Serial.available() > 0)
  {
    int c = Serial.read();
    if (c < 0)
    {
      return;
    }
    if (c == '\r' || c == '\n')
    {
      if (serialCommandLength == 0)
      {
        continue;
      }
      serialCommandBuffer[serialCommandLength] = '\0';
      serialCommandLength = 0;
      handleSerialCommand(serialCommandBuffer);
      continue;
    }
    if (serialCommandLength < sizeof(serialCommandBuffer) - 1)
    {
      serialCommandBuffer[serialCommandLength++] = (char)c;
    }
  }
}
