// SHE library
// Copyright (C) 2026  Libre 3D Modeler contributors
//
// This file is released under the terms of the MIT license.
// Read LICENSE.txt for more information.

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "she/android/android_system.h"

#include <SDL.h>
#include <jni.h>

#include <cstdlib>
#include <mutex>

// Folders set by the Java activity before the program starts
static std::string envOr(const char* name, const char* def)
{
  const char* v = std::getenv(name);
  return v && *v ? v : def;
}

// The folder that holds data/ (the program's files)
std::string _AndroidDataDir = envOr("L3D_DATA_DIR", "/data/local/tmp");
// The folder for the user's files that the device shows over USB
std::string _AndroidStorageDir = envOr("L3D_STORAGE_DIR", "/sdcard");

namespace {

  std::mutex touchMutex;
  std::vector<she::android::Touch> touches;

  // The activity and its class: the static Java methods are called on them
  struct Java {
    JNIEnv* env;
    jobject activity;
    jclass cls;
    Java() {
      env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
      activity = static_cast<jobject>(SDL_AndroidGetActivity());
      cls = env->GetObjectClass(activity);
    }
    ~Java() {
      env->DeleteLocalRef(cls);
      env->DeleteLocalRef(activity);
    }
    std::string str(jstring s) {
      if (!s) return {};
      const char* c = env->GetStringUTFChars(s, nullptr);
      std::string r = c;
      env->ReleaseStringUTFChars(s, c);
      env->DeleteLocalRef(s);
      return r;
    }
  };

} // namespace

namespace she {
namespace android {

std::vector<Touch> takeTouches()
{
  std::lock_guard<std::mutex> lock(touchMutex);
  std::vector<Touch> r;
  r.swap(touches);
  return r;
}

double density()
{
  const double d = std::atof(envOr("L3D_DENSITY", "1").c_str());
  return d > 0 ? d : 1;
}

std::string pickFile(bool save, const std::string& title, const std::string& name,
                     const std::vector<std::string>& extensions)
{
  Java j;
  jmethodID m = j.env->GetStaticMethodID(j.cls, "pickFile", "(ZLjava/lang/String;Ljava/lang/String;[Ljava/lang/String;)Ljava/lang/String;");
  if (!m) {
    j.env->ExceptionClear();
    return {};
  }
  jclass strCls = j.env->FindClass("java/lang/String");
  jobjectArray exts = j.env->NewObjectArray(jsize(extensions.size()), strCls, nullptr);
  for (size_t i = 0; i < extensions.size(); ++i) {
    jstring e = j.env->NewStringUTF(extensions[i].c_str());
    j.env->SetObjectArrayElement(exts, jsize(i), e);
    j.env->DeleteLocalRef(e);
  }
  jstring jt = j.env->NewStringUTF(title.c_str());
  jstring jn = j.env->NewStringUTF(name.c_str());
  // blocks this thread until the picker closes
  auto res = static_cast<jstring>(j.env->CallStaticObjectMethod(j.cls, m, jboolean(save), jt, jn, exts));
  if (j.env->ExceptionCheck()) {
    j.env->ExceptionClear();
    res = nullptr;
  }
  j.env->DeleteLocalRef(jt);
  j.env->DeleteLocalRef(jn);
  j.env->DeleteLocalRef(exts);
  j.env->DeleteLocalRef(strCls);
  return j.str(res);
}

} // namespace android
} // namespace she

// Shows the system share sheet for a file (Share command, fs.shareFile in scripts)
void _AndroidShareFile(const std::string& path)
{
  Java j;
  jmethodID m = j.env->GetStaticMethodID(j.cls, "shareFile", "(Ljava/lang/String;)V");
  if (!m) {
    j.env->ExceptionClear();
    return;
  }
  jstring p = j.env->NewStringUTF(path.c_str());
  j.env->CallStaticVoidMethod(j.cls, m, p);
  if (j.env->ExceptionCheck())
    j.env->ExceptionClear();
  j.env->DeleteLocalRef(p);
}

// Called by the Java view (L3DActivity.nativeTouch) on the UI thread
extern "C" JNIEXPORT void JNICALL
Java_org_libre3dmodeler_android_L3DActivity_nativeTouch(JNIEnv*, jclass, jint type, jint id, jint pen,
                                                       jfloat x, jfloat y, jfloat pressure)
{
  {
    std::lock_guard<std::mutex> lock(touchMutex);
    touches.push_back({type, id, int(pen), x, y, pressure});
  }
  // wakes the event loop
  SDL_Event ev{};
  ev.type = SDL_USEREVENT;
  SDL_PushEvent(&ev);
}
