// The receiver's sketch as one text for the tests: the .ino with its modules from src/ put in where they are included.
import { existsSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

export const sketchFolder = join(dirname(fileURLToPath(import.meta.url)), "../arduino/Treebeard_ESP32_Display_Runtime");

export function readSketch() {
  const seen = new Set();
  const read = (path) => {
    seen.add(path);
    return readFileSync(path, "utf8").replace(/\r\n/g, "\n").replace(/^#include "([^"]+)"$/gm, (line, name) => {
      const file = join(dirname(path), name);
      // Left as they are: system headers, and the art, fonts and phone page, which are large and have their own tests.
      if (!file.startsWith(join(sketchFolder, "src")) || !existsSync(file)) return line;
      return seen.has(file) ? "" : read(file);
    });
  };
  return read(join(sketchFolder, "Treebeard_ESP32_Display_Runtime.ino"));
}
