#include <android_native_app_glue.h>
#include <android/log.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <string>
#include "renderer.h"
#include "graphics_settings.h"

#define LOG_TAG "ETS1Android"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static EGLDisplay display = EGL_NO_DISPLAY;
static EGLSurface surface = EGL_NO_SURFACE;
static EGLContext context = EGL_NO_CONTEXT;
static ets1::GraphicsSettings graphicsSettings;\nstatic std::string graphicsConfigPath;\n\nstatic int32_t handleInput(android_app* app, AInputEvent* event) {\n    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) return 0;\n    const int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;\n    if (action != AMOTION_EVENT_ACTION_UP) return 1;\n    const float x = AMotionEvent_getX(event, 0);\n    const float y = AMotionEvent_getY(event, 0);\n    ets1::handleTouch(x, y, 1, graphicsSettings);\n    if (!graphicsConfigPath.empty()) ets1::saveGraphicsSettings(graphicsConfigPath, graphicsSettings);\n    return 1;\n}

static bool initEgl(ANativeWindow* window) {
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) return false;
    const EGLint attrs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_NONE
    };
    EGLConfig config{};
    EGLint count = 0;
    if (!eglChooseConfig(display, attrs, &config, 1, &count) || count == 0) return false;
    EGLint format = 0;
    eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &format);
    ANativeWindow_setBuffersGeometry(window, 0, 0, format);
    const EGLint ctxAttrs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttrs);
    surface = eglCreateWindowSurface(display, config, window, nullptr);
    if (context == EGL_NO_CONTEXT || surface == EGL_NO_SURFACE) return false;
    return eglMakeCurrent(display, surface, surface, context) == EGL_TRUE;
}

static void destroyEgl() {
    if (display != EGL_NO_DISPLAY) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context != EGL_NO_CONTEXT) eglDestroyContext(display, context);
        if (surface != EGL_NO_SURFACE) eglDestroySurface(display, surface);
        eglTerminate(display);
    }
    display = EGL_NO_DISPLAY;
    surface = EGL_NO_SURFACE;
    context = EGL_NO_CONTEXT;
}

static void handleCmd(android_app* app, int32_t cmd) {
    if (cmd == APP_CMD_INIT_WINDOW && app->window) {
        if (initEgl(app->window)) {
            ets1::initRenderer();
            ets1::resizeRenderer(ANativeWindow_getWidth(app->window), ANativeWindow_getHeight(app->window));

            const ets1::DeviceCapabilities device = ets1::detectDeviceCapabilities();
            const std::string configPath = std::string(app->activity->internalDataPath) + "/graphics.cfg";
            graphicsSettings = ets1::loadGraphicsSettings(configPath, device);
            if (!ets1::saveGraphicsSettings(configPath, graphicsSettings)) {
                LOGE("Could not save graphics settings to %s", configPath.c_str());
            }
            const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
            const char* glVersion = reinterpret_cast<const char*>(glGetString(GL_VERSION));
            LOGI("Graphics profile: %s, scale=%d%%, RAM proxy=%dMB, physical RAM=%dMB",
                 ets1::presetName(graphicsSettings.preset), graphicsSettings.renderScalePercent,
                 device.memoryClassMb, device.totalRamMb);
            LOGI("GPU: %s | OpenGL: %s | max texture: %d",
                 glRenderer ? glRenderer : "unknown", glVersion ? glVersion : "unknown",
                 device.maxTextureSize);
            LOGI("Native renderer initialized (bootstrap stage; game scene not implemented yet)");
        } else {
            LOGE("EGL initialization failed");
        }
    } else if (cmd == APP_CMD_TERM_WINDOW) {
        ets1::shutdownRenderer();
        destroyEgl();
    }
}

void android_main(android_app* app) {
    app_dummy();
    app->onAppCmd = handleCmd;\n    app->onInputEvent = handleInput;
    while (true) {
        int events = 0;
        android_poll_source* source = nullptr;
        while (ALooper_pollOnce(display == EGL_NO_DISPLAY ? -1 : 0, nullptr, &events,
                                reinterpret_cast<void**>(&source)) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) {
                destroyEgl();
                return;
            }
        }
        if (display != EGL_NO_DISPLAY && surface != EGL_NO_SURFACE) {
            ets1::drawFrame(graphicsSettings);
            eglSwapBuffers(display, surface);
        }
    }
}
