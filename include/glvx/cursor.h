#pragma once

#include <GLFW/glfw3.h>
#include <cstdint>
#include <vector>

#include "glvx/vector.h"

namespace glvx {

class Window;

class Cursor {
public:
    // SFML-compatible system cursor types.
    //
    // Availability:
    // - Windows: all 21 types are native. ArrowWait/Wait/Help are copied from
    //   the Win32 system cursors (IDC_APPSTARTING/IDC_WAIT/IDC_HELP) at load
    //   time, keeping their real hotspots.
    // - Linux/X11: all 21 types are loaded from the active X cursor theme
    //   (see loadSystemPixels); GLFW standard shapes are a fallback only.
    //
    // The 8 single-headed size types (SizeLeft/Right/Top/Bottom and the 4
    // single-corner types) are the double-headed system shapes, as on SFML's
    // Windows behavior.
    enum class Type {
        Arrow,
        ArrowWait,
        Wait,
        Text,
        Hand,
        SizeHorizontal,
        SizeVertical,
        SizeTopLeftBottomRight,
        SizeBottomLeftTopRight,
        SizeLeft,
        SizeRight,
        SizeTop,
        SizeBottom,
        SizeTopLeft,
        SizeBottomRight,
        SizeBottomLeft,
        SizeTopRight,
        SizeAll,
        Cross,
        Help,
        NotAllowed,
        // Sentinel: the number of cursor types above (not a real cursor type).
        TypeCount
    };

    Cursor();
    ~Cursor();

    Cursor(const Cursor& other) = delete;
    Cursor& operator=(const Cursor& other) = delete;

    bool loadFromSystem(Type type);

    // pixels is an RGBA8888 buffer of size.x * size.y pixels.
    // Returns false (and leaves the cursor unchanged) if pixels is null or
    // size is zero.
    bool loadFromPixels(const unsigned char* pixels, Vector2u size, Vector2u hotspot);

    // Loads the platform-native system cursor bitmap for `type` as a top-down
    // RGBA8888 buffer, together with its real hotspot.
    // - Windows: from the system cursor resource (IDC_*), decoding the
    //   monochrome masks used by the beam/cross types.
    // - Linux/X11: from the active X cursor theme (Xcursor's built-in
    //   "default" theme when no theme is configured), so the diagonal and
    //   not-allowed shapes get real bitmaps too.
    // Returns false if the platform has no native bitmap for `type`.
    static bool loadSystemPixels(
        Type type,
        std::vector<unsigned char>& out_pixels,
        uint32_t& out_width,
        uint32_t& out_height,
        uint32_t& out_hotspot_x,
        uint32_t& out_hotspot_y
    );

    // Destroys the underlying cursor object, if any.
    void release();

    friend class Window;

private:
    GLFWcursor* m_glfw_cursor = nullptr;
};

}
