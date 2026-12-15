// Libre 3D Modeler

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/crash_log.h"

#include <cstdio>
#include <cstdint>
#include <string>

#ifdef _WIN32
#include <windows.h>

void dumpCrashLog(const char* what)
{
  void* frames[32];
  const USHORT count = CaptureStackBackTrace(0, 32, frames, nullptr);
  const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));

  std::string path;
  char modulePath[MAX_PATH] = {};
  if (GetModuleFileNameA(nullptr, modulePath, MAX_PATH)) {
    path = modulePath;
    const size_t slash = path.find_last_of("\\/");
    path = slash != std::string::npos ? path.substr(0, slash + 1) : std::string();
    path += "crash.log";
  }
  FILE* f = path.empty() ? nullptr : std::fopen(path.c_str(), "a");

  auto emit = [&](const char* line) {
    std::fprintf(stderr, "%s\n", line);
    if (f) std::fprintf(f, "%s\n", line);
  };

  char buf[256];
  std::snprintf(buf, sizeof(buf), "CRASH: %s", what ? what : "(unknown)");
  emit(buf);
  for (USHORT i = 0; i < count; ++i) {
    const uintptr_t rva = reinterpret_cast<uintptr_t>(frames[i]) - base;
    std::snprintf(buf, sizeof(buf), "  #%02u rva=%04llx", i, (unsigned long long)rva);
    emit(buf);
  }
  if (f) std::fclose(f);
  std::fflush(stderr);
}

#else

void dumpCrashLog(const char* what)
{
  std::fprintf(stderr, "CRASH: %s\n", what ? what : "(unknown)");
  std::fflush(stderr);
}

#endif
