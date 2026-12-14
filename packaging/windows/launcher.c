// Libre 3D Modeler: the launcher at the top of the Windows package.
//
// The program and everything it needs (its DLLs, data/) live in the app\ folder next to this
// file, so the package shows only this launcher. It runs app\libre3dmodeler.exe with the same
// arguments and returns its exit code (Windows finds the DLLs in the program's own folder).
//
// Built by the packaging step (MinGW): windres launcher.rc + gcc -municode -mwindows launcher.c

#ifndef UNICODE
#define UNICODE
#endif
#include <windows.h>
#include <wchar.h>

// the arguments of the launcher's command line, without its own name
static const wchar_t* argumentsOf(const wchar_t* cmd)
{
  if (*cmd == L'"') {
    ++cmd;
    while (*cmd && *cmd != L'"') ++cmd;
    if (*cmd) ++cmd;
  }
  else
    while (*cmd && *cmd != L' ' && *cmd != L'\t') ++cmd;
  while (*cmd == L' ' || *cmd == L'\t') ++cmd;
  return cmd;
}

int wmain(void)
{
  wchar_t dir[MAX_PATH * 2];
  const DWORD n = GetModuleFileNameW(NULL, dir, MAX_PATH * 2);
  if (n == 0 || n >= MAX_PATH * 2) return 1;
  wchar_t* slash = wcsrchr(dir, L'\\');
  if (slash) *slash = 0;

  wchar_t exe[MAX_PATH * 2 + 64];
  swprintf(exe, sizeof(exe) / sizeof(exe[0]), L"%ls\\app\\libre3dmodeler.exe", dir);
  if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
    MessageBoxW(NULL, L"The program was not found in the app folder next to this launcher.\n"
                      L"Keep the launcher and the app folder together.",
                L"Libre 3D Modeler", MB_ICONERROR);
    return 1;
  }

  const wchar_t* args = argumentsOf(GetCommandLineW());
  const size_t len = wcslen(exe) + wcslen(args) + 8;
  wchar_t* cmd = (wchar_t*)HeapAlloc(GetProcessHeap(), 0, len * sizeof(wchar_t));
  if (!cmd) return 1;
  swprintf(cmd, len, L"\"%ls\" %ls", exe, args);

  STARTUPINFOW si;
  PROCESS_INFORMATION pi;
  ZeroMemory(&si, sizeof(si));
  si.cb = sizeof(si);
  ZeroMemory(&pi, sizeof(pi));
  // the output of the launcher (when it has one, e.g. redirected) goes to the program's
  const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
  if (out && out != INVALID_HANDLE_VALUE) {
    si.dwFlags |= STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = out;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
  }
  if (!CreateProcessW(exe, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) {
    MessageBoxW(NULL, L"The program could not be started.", L"Libre 3D Modeler", MB_ICONERROR);
    return 1;
  }
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 0;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return (int)code;
}
