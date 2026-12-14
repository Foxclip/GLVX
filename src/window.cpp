#ifdef _WIN32
#define NOMINMAX
#define GLFW_EXPOSE_NATIVE_WIN32
#include <windows.h>
#endif
#include "glvx/window.h"
#include "glvx/shader.h"
#include "glvx/shaders/simple.h"
#include "glvx/shaders/subpixel.h"
#include "glvx/uniform_buffer.h"
#include "glvx/image.h"
#include "glvx/keyboard.h"
#include "glvx/mouse.h"
#include "glvx/render_texture.h"
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#include <GLFW/glfw3native.h>
#endif

namespace glvx {

int Window::m_active_window_count = 0;
bool Window::m_glfw_initialized = false;

Window::~Window() {
    close();
}

void Window::create(int width, int height, const char* title, int msaa_samples, bool minimized, bool resizable) {
    START_TRY
    close();

    if (!m_glfw_initialized) {
        if (!glfwInit()) {
            throw std::runtime_error("Failed to initialize GLFW");
        }
        m_glfw_initialized = true;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    // Keep single-sample: display() blits the offscreen texture here, and a
    // multisampled target rejects scaled blits (GL_INVALID_OPERATION). MSAA is done in the RenderTexture.
    glfwWindowHint(GLFW_SAMPLES, 0);
    glfwWindowHint(GLFW_RESIZABLE, resizable ? GLFW_TRUE : GLFW_FALSE);
#ifdef _WIN32
    if (minimized) {
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    }
#endif

    m_window = glfwCreateWindow(width, height, title, nullptr, nullptr);
    if (!m_window) {
        throw std::runtime_error("Failed to create GLFW window");
    }

#ifdef _WIN32
    if (minimized) {
        ShowWindow(glfwGetWin32Window(m_window), SW_SHOWMINNOACTIVE);
    }
#endif

    for (size_t i = 0; i < m_system_cursors.size(); ++i) {
        m_system_cursors[i].loadFromSystem(static_cast<Cursor::Type>(i));
    }
#ifdef __linux__
    // The intervening id for the cursor-change router (see setMouseCursor);
    // Window-owned so it stays valid for the window's whole lifetime.
    if (m_route_cursor) {
        glfwDestroyCursor(m_route_cursor);
    }
    m_route_cursor = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
#endif

    glfwMakeContextCurrent(m_window);

    m_current_width = width;
    m_current_height = height;
    // GLFW does not expose the default framebuffer sample count through
    // glfwGetWindowAttrib, so remember the requested count instead.
    m_msaa_samples = msaa_samples;
    m_headless = minimized;

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        glfwDestroyWindow(m_window);
        throw std::runtime_error("Failed to initialize GLAD");
    }

    glfwSetWindowUserPointer(m_window, this);

    enableInputEvents();

    m_uniform_buffer_uptr = std::make_unique<UniformBuffer>();
    m_uniform_buffer_uptr->createObjectUBO();
    common::uniform_buffer = m_uniform_buffer_uptr.get();

    m_default_shader_uptr = std::make_unique<Shader>(shaders::simple_vert, shaders::simple_frag, true);
    common::default_shader = m_default_shader_uptr.get();
    m_subpixel_shader_uptr = std::make_unique<Shader>(shaders::subpixel_vert, shaders::subpixel_frag, true);
    common::subpixel_shader = m_subpixel_shader_uptr.get();
    syncOffscreenTexture();
    ++m_active_window_count;
    END_TRY
}

bool Window::isOpen() const {
    return m_window != nullptr;
}

int Window::getWidth() const {
    return m_current_width;
}

int Window::getHeight() const {
    return m_current_height;
}

int Window::getSamples() const {
    return m_msaa_samples;
}

Vector2i Window::getSize() const {
    return Vector2i(m_current_width, m_current_height);
}

Vector2f Window::getCenter() const {
    return Vector2f(static_cast<float>(m_current_width) / 2.0f, static_cast<float>(m_current_height) / 2.0f);
}

void glvx::Window::setView(const View& view) {
    m_view = view.getViewMatrix(
        static_cast<float>(m_current_width),
        static_cast<float>(m_current_height),
        true
    );
    m_inv_view = view.getInvViewMatrix(
        static_cast<float>(m_current_width),
        static_cast<float>(m_current_height),
        true
    );
    m_projection = view.getProjectionMatrix(
        static_cast<float>(m_current_width),
        static_cast<float>(m_current_height)
    );
}

void Window::setSize(int width, int height) {
    glfwSetWindowSize(m_window, width, height);
    processWindowSize(width, height);
}

void Window::setSize(const Vector2i& size) {
    setSize(size.x, size.y);
}

void Window::setTitle(const std::string& title) const {
    glfwSetWindowTitle(m_window, title.c_str());
}

void Window::clear(const Color& color) const {
    if (!isOpen()) {
        return;
    }
    RenderTarget::clear(color);
}

void Window::draw(const Drawable& drawable, const RenderStates& states) const {
    if (!isOpen()) {
        return;
    }
    RenderTarget::draw(drawable, states);
}

void Window::display() const {
    if (!isOpen()) {
        return;
    }
    // The render target is always the offscreen FBO; resolve its MSAA first.
    m_offscreen_texture_uptr->display();
    if (!m_headless) {
        int fb_width = 0;
        int fb_height = 0;
        glfwGetFramebufferSize(m_window, &fb_width, &fb_height);
        if (fb_width > 0 && fb_height > 0) {
            // Visible window: present the FBO contents by blitting them into
            // the default framebuffer, then swap. Reading GL_FRONT back from
            // the default framebuffer is unreliable on X11 (it can return
            // black), but the FBO read in readPixels() is not, and this keeps
            // the window showing its content.
            GL_CALL(glBindFramebuffer(GL_READ_FRAMEBUFFER, m_offscreen_texture_uptr->getFBO()));
            GL_CALL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0));
            GL_CALL(glBlitFramebuffer(0, 0, m_current_width, m_current_height, 0, 0, fb_width, fb_height, GL_COLOR_BUFFER_BIT, GL_NEAREST));
            GL_CALL(glBindFramebuffer(GL_READ_FRAMEBUFFER, 0));
            GL_CALL(glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0));
            glfwSwapBuffers(m_window);
        }
    }
#ifndef NDEBUG
    // Per-frame GL error check (see glvx_common.h): drains the errors
    // accumulated since the previous present. Skipped when per-call
    // checking is enabled, since errors are already handled per call.
    if (!gl_error_check_per_call) {
        check_opengl_errors_all();
    }
#endif
}

Image Window::readPixels() const {
    if (m_offscreen_texture_uptr) {
        // The texture stores texels bottom-up, like the default framebuffer
        // does before readback, so flip to the same top-down orientation.
        Image image = m_offscreen_texture_uptr->readPixels();
        image.flipY();
        return image;
    }

    std::vector<unsigned char> pixels(m_current_width * m_current_height * 4);
    GL_CALL(glBindFramebuffer(GL_FRAMEBUFFER, 0));
    GL_CALL(glReadBuffer(GL_FRONT));
    GL_CALL(glReadPixels(0, 0, m_current_width, m_current_height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data()));

    Image image(m_current_width, m_current_height, std::move(pixels));
    image.flipY();
    // The framebuffer stores premultiplied color; convert back to straight
    // alpha so readback matches the colors that were set/cleared.
    image.unpremultiply();
    return image;
}

bool Window::saveScreenshot(const std::string& file_path) const {
    Image image = readPixels();
    return image.saveToFile(file_path);
}

void Window::setMouseCursor(const Cursor& cursor) {
    if (!m_window) {
        return;
    }
    if (cursor.m_glfw_cursor) {
#ifdef __linux__
        // On a change, send the Window-owned arrow immediately before the
        // target: the server needs to see a different id go through right
        // before the target or a post-burst change can be ignored. The pair
        // is sent synchronously because a caller's Cursor may be destroyed
        // between calls, so no cursor pointer can be held across frames.
        // A null m_cursor_on_wire (first call, or after a reset to
        // GLFW_CURSOR_NORMAL) also routes: the server may ignore the very
        // first id it sees after a burst even across a reset.
        if (m_route_cursor
            && (!m_cursor_on_wire || cursor.m_glfw_cursor != m_cursor_on_wire)) {
            glfwSetCursor(m_window, m_route_cursor);
        }
#endif
        glfwSetCursor(m_window, cursor.m_glfw_cursor);
        m_cursor_on_wire = cursor.m_glfw_cursor;
    } else {
        glfwSetInputMode(m_window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        m_cursor_on_wire = nullptr;
    }
}

void Window::setMouseCursor(Cursor::Type type) {
    size_t index = static_cast<size_t>(type);
    if (index < m_system_cursors.size()) {
        setMouseCursor(m_system_cursors[index]);
    }
}

void Window::setCursorVisible(bool visible) {
    glfwSetInputMode(m_window, GLFW_CURSOR, visible ? GLFW_CURSOR_NORMAL : GLFW_CURSOR_HIDDEN);
}

bool Window::isCursorHidden() const {
    if (!m_window) {
        return false;
    }
    return glfwGetInputMode(m_window, GLFW_CURSOR) == GLFW_CURSOR_HIDDEN;
}

void Window::setMouseGrabEnabled(bool enabled) {
    glfwSetInputMode(m_window, GLFW_CURSOR, enabled ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
}

void Window::setVerticalSyncEnabled(bool enabled) {
    glfwSwapInterval(enabled ? 1 : 0);
}

GLFWwindow* Window::getWindowHandle() const {
    return m_window;
}

void Window::pushEvent(const Event& event) {
    if (m_event_queue.size() > max_event_queue_size) {
        m_event_queue.pop();
    }
    m_event_queue.push(event);
}

bool Window::pollEvent(Event& event) {
    glfwPollEvents();
    if (m_event_queue.empty()) {
        return false;
    }
    event = m_event_queue.front();
    m_event_queue.pop();
    return true;
}

bool Window::waitEvent(Event& event) {
    while (m_event_queue.empty()) {
        glfwWaitEvents();
    }
    event = m_event_queue.front();
    m_event_queue.pop();
    return true;
}

void Window::clearEventQueue() {
    std::queue<Event> empty;
    std::swap(m_event_queue, empty);
}

void Window::enableInputEvents() {
    glfwSetFramebufferSizeCallback(m_window, framebufferSizeCallback);
    glfwSetCursorPosCallback(m_window, mouseMoveCallbackGLFW);
    glfwSetMouseButtonCallback(m_window, mouseButtonCallbackGLFW);
    glfwSetScrollCallback(m_window, scrollCallbackGLFW);
    glfwSetKeyCallback(m_window, keyCallbackGLFW);
    glfwSetCharCallback(m_window, charCallbackGLFW);
    glfwSetWindowFocusCallback(m_window, focusCallbackGLFW);
    glfwSetWindowPosCallback(m_window, windowPosCallbackGLFW);
    glfwSetWindowCloseCallback(m_window, closeCallbackGLFW);
}

void Window::disableInputEvents() {
    glfwSetFramebufferSizeCallback(m_window, nullptr);
    glfwSetCursorPosCallback(m_window, nullptr);
    glfwSetMouseButtonCallback(m_window, nullptr);
    glfwSetScrollCallback(m_window, nullptr);
    glfwSetKeyCallback(m_window, nullptr);
    glfwSetCharCallback(m_window, nullptr);
    glfwSetWindowFocusCallback(m_window, nullptr);
    glfwSetWindowPosCallback(m_window, nullptr);
    glfwSetWindowCloseCallback(m_window, nullptr);
}

unsigned int Window::getRenderTargetFbo() const {
    if (m_offscreen_texture_uptr) {
        return m_offscreen_texture_uptr->getRenderTargetFbo();
    }
    return 0;
}

void Window::syncOffscreenTexture() {
    // Always render to an offscreen texture of the window's logical size.
    // This makes readPixels() swap-independent and reliable: on X11 a visible
    // window's default framebuffer is not a dependable readback source
    // (glfwSwapBuffers may not present the front buffer in a way glReadPixels
    // sees, so reading GL_FRONT returns black). The offscreen FBO is the
    // single source of truth for both display (blitted to the window in
    // display()) and readback, for headless and visible windows alike.
    if (!m_offscreen_texture_uptr) {
        m_offscreen_texture_uptr = std::make_unique<RenderTexture>(m_current_width, m_current_height, m_msaa_samples);
    } else {
        m_offscreen_texture_uptr->resize(m_current_width, m_current_height, false);
    }
}

int Window::getRenderTargetWidth() const {
    return m_current_width;
}

int Window::getRenderTargetHeight() const {
    return m_current_height;
}

void Window::processWindowSize(int width, int height) {
    // A minimized or hidden window reports a 0x0 framebuffer;
    // keep the last known logical size in that case.
    if (width > 0 && height > 0) {
        m_current_width = width;
        m_current_height = height;
        GL_CALL(glViewport(0, 0, m_current_width, m_current_height));
    }
    syncOffscreenTexture();
}

void Window::framebufferSizeCallback(GLFWwindow* glfw_window, int width, int height) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(glfw_window))) {
        win->processWindowSize(width, height);

        Event event;
        event.type = EventType::Resized;
        event.size.width = static_cast<unsigned int>(width);
        event.size.height = static_cast<unsigned int>(height);
        win->pushEvent(event);
    }
}

void Window::mouseMoveCallbackGLFW(GLFWwindow* window, double x_pos, double y_pos) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        Event event;
        event.type = EventType::MouseMoved;
        event.mouseMove.x = static_cast<int>(x_pos);
        event.mouseMove.y = static_cast<int>(y_pos);
        win->pushEvent(event);
    }
}

void Window::mouseButtonCallbackGLFW(GLFWwindow* window, int button, int action, int mods) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        double x_pos, y_pos;
        glfwGetCursorPos(window, &x_pos, &y_pos);

        Mouse::Button mb = static_cast<Mouse::Button>(button);
        bool pressed = (action == GLFW_PRESS);
        Mouse::setButtonState(mb, pressed);

        Event event;
        event.type = pressed ? EventType::MouseButtonPressed : EventType::MouseButtonReleased;
        event.mouseButton.button = mb;
        event.mouseButton.x = static_cast<int>(x_pos);
        event.mouseButton.y = static_cast<int>(y_pos);
        win->pushEvent(event);
    }
}

void Window::scrollCallbackGLFW(GLFWwindow* window, double x_offset, double y_offset) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        double x_pos, y_pos;
        glfwGetCursorPos(window, &x_pos, &y_pos);

        Event event;
        event.type = EventType::MouseWheelScrolled;
        event.mouseWheel.delta = static_cast<float>(y_offset);
        event.mouseWheel.x = static_cast<int>(x_pos);
        event.mouseWheel.y = static_cast<int>(y_pos);
        win->pushEvent(event);
    }
}

void Window::keyCallbackGLFW(GLFWwindow* window, int key, int scan_code, int action, int mods) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        Key k = static_cast<Key>(key);
        Modifier modifier = glfwToModifier(mods);

        bool pressed = (action == GLFW_PRESS);
        bool repeated = (action == GLFW_REPEAT);

        Keyboard::setKeyState(k, pressed);

        Event event;
        event.type = pressed ? EventType::KeyPressed : EventType::KeyReleased;
        event.key.code = k;
        event.key.modifier = modifier;
        event.key.alt_gr = (mods == (GLFW_MOD_CONTROL | GLFW_MOD_ALT));
        win->pushEvent(event);
    }
}

void Window::charCallbackGLFW(GLFWwindow* window, unsigned int code_point) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        Event event;
        event.type = EventType::TextEntered;
        event.text.unicode = static_cast<char32_t>(code_point);
        win->pushEvent(event);
    }
}

void Window::focusCallbackGLFW(GLFWwindow* window, int focused) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        Event event;
        event.type = focused ? EventType::FocusGained : EventType::FocusLost;
        win->pushEvent(event);
    }
}

void Window::windowPosCallbackGLFW(GLFWwindow* window, int x, int y) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        Event event;
        event.type = EventType::Moved;
        event.pos.x = x;
        event.pos.y = y;
        win->pushEvent(event);
    }
}

void Window::closeCallbackGLFW(GLFWwindow* window) {
    if (Window* win = static_cast<Window*>(glfwGetWindowUserPointer(window))) {
        Event event;
        event.type = EventType::Closed;
        win->pushEvent(event);
    }
}

void Window::close() {
    if (m_window == nullptr) {
        return;
    }

    --m_active_window_count;

    if (m_glfw_initialized) {
        glfwMakeContextCurrent(m_window);

        m_offscreen_texture_uptr.reset();
        m_default_shader_uptr.reset();
        m_subpixel_shader_uptr.reset();
        m_uniform_buffer_uptr.reset();

        for (Cursor& system_cursor : m_system_cursors) {
            system_cursor.release();
        }
#ifdef __linux__
        // Destroyed here rather than in ~Window: a create→close→create cycle
        // must not leak it, and the handle must be gone before any
        // glfwTerminate() (which destroys all remaining cursors).
        if (m_route_cursor) {
            glfwDestroyCursor(m_route_cursor);
            m_route_cursor = nullptr;
        }
#endif
        m_cursor_on_wire = nullptr;

        glfwDestroyWindow(m_window);
        m_window = nullptr;
    }

    if (m_active_window_count == 0) {
        Keyboard::reset();
        Mouse::reset();
        glfwTerminate();
        m_glfw_initialized = false;
    }
}

}
