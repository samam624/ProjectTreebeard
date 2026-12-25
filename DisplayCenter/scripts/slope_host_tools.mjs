// Keep the compiler and its runtime DLLs on the same path for all three host replays.
import { existsSync } from "node:fs";
import { delimiter, dirname, isAbsolute } from "node:path";

const msys = "C:/msys64/ucrt64/bin/g++.exe";
export const cxx = process.env.CXX ?? (existsSync(msys) ? msys : "g++");
export const env = process.platform === "win32" && isAbsolute(cxx)
  ? { ...process.env, PATH: dirname(cxx) + delimiter + process.env.PATH }
  : process.env;
