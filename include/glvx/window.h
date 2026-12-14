#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "glvx/glvx_common.h"
#include "glvx/uniform_buffer.h"
#include "glvx/view.h"
#include "glvx/drawable.h"
#include "glvx/shader.h"
#include "glvx/image.h"
#include <array>
#include "glvx/vector.h"
#include "glvx/render_target.h"
#include "glvx/cursor.h"
#include "glvx/event.h"
#include "glvx/render_texture.h"
#include <memory>
#include <queue>

class InputTestsModule;
class ApplicationTestsModule;

namespace glvx {

const int DEFAULT_WINDOW_WIDTH = 800;
const int DEFAULT_WINDOW_HEIGHT = 600;

class Window : public RenderTarget {
public:
    ~Window();
    void create(
        int width = DEFAULT_WINDOW_WIDTH,
        int height = DEFAULT_WINDOW_HEIGHT,
        const char* title = "GLVX window",
        int msaa_samples = 0,
        bool minimized = false,
        // false sets fixed PMin/PMax size hints; tiling WMs (i3) auto-float such windows
        bool resizable = true
    );
    void close();
    bool isOpen() const;
    int getWidth() const;
    int getHeight() const;
    int getSamples() const;
    Vector2i getSize() const;
    Vector2f getCenter() const;
    void setView(const View& view) override;
    void clear(const Color& color) const override;
    void draw(const Drawable& drawable, const RenderStates& states = RenderStates()) const override;
    void setSize(int width, int height);
    void setSize(const Vector2i& size);
    void setTitle(const std::string& title) const;
    void display() const;
    Image readPixels() const;
    bool saveScreenshot(const std::string& file_path) const;

    void setMouseCursor(const Cursor& cursor);
    void setMouseCursor(Cursor::Type type);
    void setCursorVisible(bool visible);
    bool isCursorHidden() const;
    void setMouseGrabEnabled(bool enabled);

    void setVerticalSyncEnabled(bool enabled);

    bool pollEvent(Event& event);
    bool waitEvent(Event& event);
    void clearEventQueue();

    GLFWwindow* getWindowHandle() const;

private:
    friend class ::InputTestsModule;
    friend class ::ApplicationTestsModule;

    std::array<Cursor, static_cast<size_t>(Cursor::Type::TypeCount)> m_system_cursors;
    GLFWwindow* m_window = nullptr;
    // Linux/X11 cursor-change router (see setMouseCursor). After a fast
    // pointer burst the X server can ignore a cursor change until a request
    // with a different cursor id goes through right before it; each change
    // therefore sends m_route_cursor (a Window-owned arrow, so always valid —
    // a caller's Cursor may be destroyed between calls) immediately followed
    // by the target. m_cursor_on_wire is only ever compared, never sent, since
    // it may dangle. No-op on other platforms.
    GLFWcursor* m_cursor_on_wire = nullptr;
    GLFWcursor* m_route_cursor = nullptr;
    int m_current_width = 0;
    int m_current_height = 0;
    std::unique_ptr<Shader> m_default_shader_uptr = nullptr;
    std::unique_ptr<Shader> m_subpixel_shader_uptr = nullptr;
    std::unique_ptr<UniformBuffer> m_uniform_buffer_uptr = nullptr;
    int m_msaa_samples = 0;
    // True for headless windows (--minimized / screenshot). On X11 a
    // minimized/hidden window still keeps a non-zero default framebuffer, so
    // the fb-size heuristic in syncOffscreenTexture() cannot detect headless
    // mode there; we render to an offscreen FBO instead so readback never
    // depends on glfwSwapBuffers actually presenting (it is a no-op for these
    // windows, leaving GL_FRONT black).
    bool m_headless = false;
    // used when the window is headless or has no usable default framebuffer
    // (minimized or hidden window); null otherwise
    std::unique_ptr<RenderTexture> m_offscreen_texture_uptr = nullptr;

    static constexpr size_t max_event_queue_size = 512;
    std::queue<Event> m_event_queue;

    unsigned int getRenderTargetFbo() const override;
    int getRenderTargetWidth() const override;
    int getRenderTargetHeight() const override;

    void syncOffscreenTexture();

    static int m_active_window_count;
    static bool m_glfw_initialized;

    void processWindowSize(int width, int height);
    void pushEvent(const Event& event);
    void enableInputEvents();
    void disableInputEvents();
    static void framebufferSizeCallback(GLFWwindow* glfw_window, int width, int height);
    static void mouseMoveCallbackGLFW(GLFWwindow* window, double x_pos, double y_pos);
    static void mouseButtonCallbackGLFW(GLFWwindow* window, int button, int action, int mods);
    static void scrollCallbackGLFW(GLFWwindow* window, double x, double y);
    static void keyCallbackGLFW(GLFWwindow* window, int key, int scan_code, int action, int mods);
    static void charCallbackGLFW(GLFWwindow* window, unsigned int code_point);
    static void focusCallbackGLFW(GLFWwindow* window, int focused);
    static void windowPosCallbackGLFW(GLFWwindow* window, int x, int y);
    static void closeCallbackGLFW(GLFWwindow* window);

};

}
