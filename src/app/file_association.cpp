// Libre 3D Modeler
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License version 2 as
// published by the Free Software Foundation.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "app/file_association.h"

#include <string>

#if defined(_WIN32)
#include <windows.h>
#include <shlobj.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace app {

#if defined(_WIN32)

namespace {

bool fileThere(const std::wstring& p)
{
  const DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring readValue(const std::wstring& key)
{
  wchar_t buf[2048];
  DWORD size = sizeof(buf);
  if (RegGetValueW(HKEY_CURRENT_USER, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
    return std::wstring();
  return buf;
}

bool setValue(const std::wstring& key, const wchar_t* name, const std::wstring& value)
{
  HKEY k;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS)
    return false;
  const LONG r = RegSetValueExW(k, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                                DWORD((value.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(k);
  return r == ERROR_SUCCESS;
}

} // namespace

void register_ase3d_files()
{
  wchar_t buf[MAX_PATH * 2];
  const DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(sizeof(buf) / sizeof(buf[0])));
  if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return;
  const std::wstring exe(buf, n);
  // the release package: Libre3DModeler.exe starts app\libre3dmodeler.exe
  std::wstring open = exe;
  const size_t slash = exe.find_last_of(L"\\/");
  if (slash != std::wstring::npos) {
    const std::wstring dir = exe.substr(0, slash);
    const size_t up = dir.find_last_of(L"\\/");
    if (up != std::wstring::npos && fileThere(dir.substr(0, up) + L"\\Libre3DModeler.exe"))
      open = dir.substr(0, up) + L"\\Libre3DModeler.exe";
  }
  const std::wstring progId = L"Libre3DModeler.ase3d";
  const std::wstring classes = L"Software\\Classes\\";
  const std::wstring command = L"\"" + open + L"\" \"%1\"";
  if (readValue(classes + progId + L"\\shell\\open\\command") == command && readValue(classes + L".ase3d") == progId)
    return;
  bool ok = setValue(classes + L".ase3d", nullptr, progId);
  ok = setValue(classes + L".ase3d\\OpenWithProgids", progId.c_str(), L"") && ok;
  ok = setValue(classes + progId, nullptr, L"Libre 3D Modeler Model") && ok;
  ok = setValue(classes + progId + L"\\DefaultIcon", nullptr, L"\"" + exe + L"\",0") && ok;
  ok = setValue(classes + progId + L"\\shell\\open\\command", nullptr, command) && ok;
  if (ok) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

#elif defined(__linux__) && !defined(__ANDROID__)

namespace {

std::string readText(const std::string& path)
{
  std::ifstream f(path);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

bool writeText(const std::string& path, const std::string& text)
{
  std::ofstream f(path, std::ios::trunc);
  f << text;
  return bool(f);
}

void makeDirs(const std::string& path)
{
  for (size_t i = 1; i <= path.size(); ++i)
    if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}

bool fileThere(const std::string& p)
{
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// a desktop-entry argument in quotes
std::string quoted(const std::string& s)
{
  std::string out = "\"";
  for (char c : s) {
    if (c == '"' || c == '`' || c == '$' || c == '\\') out += '\\';
    out += c;
  }
  return out + "\"";
}

} // namespace

void register_ase3d_files()
{
  const char* home = std::getenv("HOME");
  if (!home || !*home) return;
  char buf[4096];
  const ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n <= 0) return;
  const std::string exe(buf, size_t(n));
  const std::string dir = exe.substr(0, exe.find_last_of('/'));
  // the release package: the Libre3DModeler launcher is above the app folder
  std::string open = exe;
  const std::string up = dir.substr(0, dir.find_last_of('/'));
  if (fileThere(up + "/Libre3DModeler")) open = up + "/Libre3DModeler";
  std::string icon = "libre3dmodeler";
  if (fileThere(dir + "/libre3dmodeler.png")) icon = dir + "/libre3dmodeler.png";

  const std::string share = std::string(home) + "/.local/share";
  const std::string mimeFile = share + "/mime/packages/libre3dmodeler-ase3d.xml";
  const std::string desktopFile = share + "/applications/libre3dmodeler-ase3d.desktop";
  const std::string mime =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
    "  <mime-type type=\"application/x-libre3dmodeler\">\n"
    "    <comment>Libre 3D Modeler model</comment>\n"
    "    <glob pattern=\"*.ase3d\"/>\n"
    "    <icon name=\"libre3dmodeler\"/>\n"
    "  </mime-type>\n"
    "</mime-info>\n";
  const std::string desktop =
    "[Desktop Entry]\n"
    "Type=Application\n"
    "Name=Libre 3D Modeler\n"
    "Comment=Low-poly 3D modeling, texture painting and animation for pixel art\n"
    "Icon=" + icon + "\n"
    "Exec=" + quoted(open) + " %f\n"
    "Terminal=false\n"
    "Categories=Graphics;3DGraphics;\n"
    "MimeType=application/x-libre3dmodeler;\n";
  if (readText(mimeFile) == mime && readText(desktopFile) == desktop) return;
  makeDirs(share + "/mime/packages");
  makeDirs(share + "/applications");
  if (!writeText(mimeFile, mime) || !writeText(desktopFile, desktop)) return;
  // the desktop learns the type and makes this program its default (in the background)
  const std::string cmd = "(update-mime-database " + quoted(share + "/mime") + "; update-desktop-database " +
                          quoted(share + "/applications") +
                          "; xdg-mime default libre3dmodeler-ase3d.desktop application/x-libre3dmodeler) >/dev/null 2>&1 &";
  if (std::system(cmd.c_str()) != 0) return;
}

#else

void register_ase3d_files() {}

#endif

} // namespace app
