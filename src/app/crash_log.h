// Libre 3D Modeler
//
// Writes a crash report (exception text + stack frame RVAs of the main module)
// to crash.log next to the executable, so a failure that escapes to the top
// level can be diagnosed from the report alone (resolve RVAs with addr2line
// against the shipped executable).

#pragma once

// Appends one crash report to crash.log (and stderr). Safe to call from
// terminate handlers and catch blocks during teardown.
void dumpCrashLog(const char* what);
