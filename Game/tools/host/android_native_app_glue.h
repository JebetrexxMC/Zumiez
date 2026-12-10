// Host stubs so main.cpp can be rendered on a desktop with Mesa (tools/host/harness.cpp). Not used on Android.
#pragma once
#include <cstdint>
#include <cstddef>
#include <EGL/egl.h>
#include "android/asset_manager.h"
#include "android/log.h"
struct AInputEvent; struct ANativeWindow;
struct ANativeActivity { AAssetManager* assetManager; const char* internalDataPath; };
struct android_app;
struct android_poll_source { void (*process)(android_app*, android_poll_source*); };
struct android_app { ANativeActivity* activity; ANativeWindow* window; void (*onAppCmd)(android_app*, int32_t); int32_t (*onInputEvent)(android_app*, AInputEvent*); int destroyRequested; };
enum { APP_CMD_INIT_WINDOW, APP_CMD_TERM_WINDOW, APP_CMD_GAINED_FOCUS, APP_CMD_LOST_FOCUS, APP_CMD_PAUSE, APP_CMD_SAVE_STATE, APP_CMD_CONFIG_CHANGED, APP_CMD_WINDOW_RESIZED };
enum { AINPUT_EVENT_TYPE_KEY = 1, AINPUT_EVENT_TYPE_MOTION = 2, AKEYCODE_BACK = 4, AKEY_EVENT_ACTION_UP = 1,
       AMOTION_EVENT_ACTION_MASK = 0xff, AMOTION_EVENT_ACTION_POINTER_INDEX_MASK = 0xff00, AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT = 8,
       AMOTION_EVENT_ACTION_DOWN = 0, AMOTION_EVENT_ACTION_UP = 1, AMOTION_EVENT_ACTION_MOVE = 2, AMOTION_EVENT_ACTION_CANCEL = 3,
       AMOTION_EVENT_ACTION_POINTER_DOWN = 5, AMOTION_EVENT_ACTION_POINTER_UP = 6 };
inline int32_t AInputEvent_getType(const AInputEvent*) { return 0; }
inline int32_t AKeyEvent_getKeyCode(const AInputEvent*) { return 0; }
inline int32_t AKeyEvent_getAction(const AInputEvent*) { return 0; }
inline int32_t AMotionEvent_getAction(const AInputEvent*) { return 0; }
inline int32_t AMotionEvent_getPointerId(const AInputEvent*, size_t) { return 0; }
inline float AMotionEvent_getX(const AInputEvent*, size_t) { return 0; }
inline float AMotionEvent_getY(const AInputEvent*, size_t) { return 0; }
inline size_t AMotionEvent_getPointerCount(const AInputEvent*) { return 0; }
inline void ANativeActivity_finish(ANativeActivity*) {}
inline void ANativeActivity_setWindowFlags(ANativeActivity*, uint32_t, uint32_t) {}
inline int ALooper_pollOnce(int, int*, int*, void**) { return -1; }
