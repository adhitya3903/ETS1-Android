#include "renderer.h"
#include <GLES2/gl2.h>

namespace ets1 {
bool initRenderer() {
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.035f, 0.055f, 0.075f, 1.0f);
    return glGetError() == GL_NO_ERROR;
}
void resizeRenderer(int width, int height) {
    glViewport(0, 0, width, height);
}
void drawFrame() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
void shutdownRenderer() {}
}
