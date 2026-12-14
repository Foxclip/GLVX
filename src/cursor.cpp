#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "glvx/cursor.h" // must be after windows include

#if defined(__linux__)
// X.h (pulled in via Xcursor.h) defines macros such as None that clash with
// glvx enum enumerators, so the X11 headers must come after all glvx headers.
#include <X11/Xcursor/Xcursor.h>
#endif

#include <cstdint>
#include <utility>
#include <vector>

namespace glvx {

#ifdef _WIN32
// Copies a Win32 system cursor to RGBA and creates a GLFWcursor.
// cursor_id is the resource id (IDC_* value), used in MAKEINTRESOURCE form.
// The hotspot comes from GetIconInfo (the cursor's real hotspot).
// Returns false if any step fails (caller falls back to arrow).
static bool createSystemCursorWin32(DWORD cursor_id, GLFWcursor** out_cursor) {
    HCURSOR h_cursor = LoadCursorW(NULL, (PCWSTR)(uintptr_t)cursor_id);
    if (!h_cursor) {
        return false;
    }

    ICONINFO icon_info = {};
    if (!GetIconInfo(h_cursor, &icon_info)) {
        return false;
    }

    if (icon_info.hbmColor == NULL) {
        // monochrome cursors have no color bitmap
        DeleteObject(icon_info.hbmMask);
        return false;
    }

    BITMAP bitmap = {};
    if (!GetObjectW(icon_info.hbmColor, sizeof(BITMAP), &bitmap)) {
        DeleteObject(icon_info.hbmColor);
        DeleteObject(icon_info.hbmMask);
        return false;
    }

    const int width = bitmap.bmWidth;
    const int height = bitmap.bmHeight;
    std::vector<unsigned char> pixels(width * height * 4);

    HDC dc = GetDC(NULL);
    BITMAPINFO bitmap_info = {};
    bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap_info.bmiHeader.biWidth = width;
    bitmap_info.bmiHeader.biHeight = -height; // top-down
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;
    GetDIBits(dc, icon_info.hbmColor, 0, height, pixels.data(), &bitmap_info, DIB_RGB_COLORS);
    ReleaseDC(NULL, dc);

    DeleteObject(icon_info.hbmColor);
    DeleteObject(icon_info.hbmMask);

    // GetDIBits yields B,G,R,A memory bytes; GLFWimage expects R,G,B,A
    for (int i = 0; i < width * height; i++) {
        std::swap(pixels[i * 4], pixels[i * 4 + 2]);
    }

    GLFWimage image = {};
    image.width = width;
    image.height = height;
    image.pixels = pixels.data();

    *out_cursor = glfwCreateCursor(&image, (int)icon_info.xHotspot, (int)icon_info.yHotspot);
    return *out_cursor != nullptr;
}
#endif

#ifdef _WIN32
// Reads a GDI bitmap into a top-down 32bpp buffer (B,G,R,A per pixel).
// 1bpp bitmaps (cursor masks) come back with each bit replicated into all
// four bytes, as GetDIBits documents for DIB_RGB_COLORS.
static bool readBitmapTopDown32(
    HBITMAP bitmap,
    int& out_width,
    int& out_height,
    std::vector<unsigned char>& out_pixels
) {
    BITMAP info = {};
    if (!GetObjectW(bitmap, sizeof(BITMAP), &info)) {
        return false;
    }
    out_width = info.bmWidth;
    out_height = info.bmHeight;
    out_pixels.assign(
        static_cast<std::size_t>(info.bmWidth) * static_cast<std::size_t>(info.bmHeight) * 4, 0
    );
    HDC dc = GetDC(NULL);
    BITMAPINFO bitmap_info = {};
    bitmap_info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap_info.bmiHeader.biWidth = info.bmWidth;
    bitmap_info.bmiHeader.biHeight = -info.bmHeight; // top-down
    bitmap_info.bmiHeader.biPlanes = 1;
    bitmap_info.bmiHeader.biBitCount = 32;
    bitmap_info.bmiHeader.biCompression = BI_RGB;
    bool ok = GetDIBits(
        dc, bitmap, 0, info.bmHeight,
        out_pixels.data(), &bitmap_info, DIB_RGB_COLORS
    ) > 0;
    ReleaseDC(NULL, dc);
    return ok;
}
#endif

bool Cursor::loadSystemPixels(
    Type type,
    std::vector<unsigned char>& out_pixels,
    uint32_t& out_width,
    uint32_t& out_height,
    uint32_t& out_hotspot_x,
    uint32_t& out_hotspot_y
) {
    out_pixels.clear();
    out_width = 0;
    out_height = 0;
    out_hotspot_x = 0;
    out_hotspot_y = 0;

#ifdef _WIN32
    // In the Windows SDK the IDC_* macros expand to MAKEINTRESOURCE (LPSTR),
    // so cast back to the numeric id.
    DWORD resource_id = 0;
    switch (type) {
        case Type::Arrow:                    resource_id = (DWORD)(uintptr_t)IDC_ARROW; break;
        case Type::ArrowWait:                resource_id = (DWORD)(uintptr_t)IDC_APPSTARTING; break;
        case Type::Wait:                     resource_id = (DWORD)(uintptr_t)IDC_WAIT; break;
        case Type::Text:                     resource_id = (DWORD)(uintptr_t)IDC_IBEAM; break;
        case Type::Hand:                     resource_id = (DWORD)(uintptr_t)IDC_HAND; break;
        case Type::SizeHorizontal:
        case Type::SizeLeft:
        case Type::SizeRight:                resource_id = (DWORD)(uintptr_t)IDC_SIZEWE; break;
        case Type::SizeVertical:
        case Type::SizeTop:
        case Type::SizeBottom:               resource_id = (DWORD)(uintptr_t)IDC_SIZENS; break;
        case Type::SizeTopLeftBottomRight:
        case Type::SizeTopLeft:
        case Type::SizeBottomRight:          resource_id = (DWORD)(uintptr_t)IDC_SIZENWSE; break;
        case Type::SizeBottomLeftTopRight:
        case Type::SizeBottomLeft:
        case Type::SizeTopRight:             resource_id = (DWORD)(uintptr_t)IDC_SIZENESW; break;
        case Type::SizeAll:                  resource_id = (DWORD)(uintptr_t)IDC_SIZEALL; break;
        case Type::Cross:                    resource_id = (DWORD)(uintptr_t)IDC_CROSS; break;
        case Type::Help:                     resource_id = (DWORD)(uintptr_t)IDC_HELP; break;
        case Type::NotAllowed:               resource_id = (DWORD)(uintptr_t)IDC_NO; break;
        case Type::TypeCount:                break; // sentinel, not a real cursor type
    }
    if (!resource_id) {
        return false;
    }

    HCURSOR h_cursor = (HCURSOR)LoadCursorW(NULL, (PCWSTR)(uintptr_t)resource_id);
    if (!h_cursor) {
        return false;
    }

    ICONINFO icon_info = {};
    if (!GetIconInfo(h_cursor, &icon_info)) {
        return false;
    }

    // Monochrome cursors (IDC_IBEAM, IDC_CROSS) have no color bitmap, only a
    // 1bpp mask whose height is twice the cursor height: the top half holds
    // each pixel's color (1 = black, 0 = white), the bottom half which
    // pixels are drawn at all.
    const bool monochrome = icon_info.hbmColor == NULL;
    const HBITMAP source_bitmap = monochrome ? icon_info.hbmMask : icon_info.hbmColor;

    int width = 0;
    int height = 0;
    std::vector<unsigned char> bits;
    const bool ok = readBitmapTopDown32(source_bitmap, width, height, bits);
    DeleteObject(icon_info.hbmColor);
    DeleteObject(icon_info.hbmMask);
    if (!ok) {
        return false;
    }
    // Only report the hotspot once the bitmap actually loaded, keeping the
    // zero-on-failure contract.
    out_hotspot_x = static_cast<uint32_t>(icon_info.xHotspot);
    out_hotspot_y = static_cast<uint32_t>(icon_info.yHotspot);

    if (monochrome) {
        const int icon_height = height / 2;
        out_pixels.assign(
            static_cast<std::size_t>(width) * static_cast<std::size_t>(icon_height) * 4, 0
        );
        for (int y = 0; y < icon_height; y++) {
            for (int x = 0; x < width; x++) {
                const std::size_t idx =
                    (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + x) * 4;
                const std::size_t visible_idx =
                    idx + static_cast<std::size_t>(icon_height) * static_cast<std::size_t>(width) * 4;
                if (bits[visible_idx] == 0) {
                    continue; // transparent
                }
                const unsigned char color = bits[idx] != 0 ? 0 : 255;
                out_pixels[idx + 0] = color;
                out_pixels[idx + 1] = color;
                out_pixels[idx + 2] = color;
                out_pixels[idx + 3] = 255;
            }
        }
        out_height = static_cast<uint32_t>(icon_height);
    }
    else {
        // The DIB bytes are B,G,R,A; we want R,G,B,A.
        for (int i = 0; i < width * height; i++) {
            std::swap(
                bits[static_cast<std::size_t>(i) * 4],
                bits[static_cast<std::size_t>(i) * 4 + 2]
            );
        }
        out_pixels = std::move(bits);
        out_height = static_cast<uint32_t>(height);
    }
    out_width = static_cast<uint32_t>(width);
    return true;
#elif defined(__linux__)
    // Each type has a primary and a fallback cursor name because themes alias
    // the classic X names and the modern CSS names differently; the first one
    // the theme provides wins. XcursorGetTheme returns NULL when neither
    // XCURSOR_THEME nor the Xcursor.theme resource is set, and Xcursor then
    // falls back to its built-in "default" theme, so passing NULL through is
    // fine.
    const char* primary_name = nullptr;
    const char* fallback_name = nullptr;
    switch (type) {
        case Type::Arrow:                  primary_name = "left_ptr";          fallback_name = "default";     break;
        case Type::ArrowWait:              primary_name = "left_ptr_watch";    fallback_name = "progress";    break;
        case Type::Wait:                   primary_name = "watch";             fallback_name = "progress";    break;
        case Type::Text:                   primary_name = "xterm";             fallback_name = "ibeam";       break;
        case Type::Hand:                   primary_name = "hand2";             fallback_name = "pointer";     break;
        case Type::SizeHorizontal:
        case Type::SizeLeft:
        case Type::SizeRight:              primary_name = "sb_h_double_arrow"; fallback_name = "ew-resize";   break;
        case Type::SizeVertical:
        case Type::SizeTop:
        case Type::SizeBottom:             primary_name = "sb_v_double_arrow"; fallback_name = "ns-resize";   break;
        // The diagonals have no reliable classic name across themes, so the
        // CSS name (canonical in the freedesktop cursor naming spec) stands alone.
        case Type::SizeTopLeftBottomRight:
        case Type::SizeTopLeft:
        case Type::SizeBottomRight:        primary_name = "nwse-resize";       fallback_name = nullptr;       break;
        case Type::SizeBottomLeftTopRight:
        case Type::SizeBottomLeft:
        case Type::SizeTopRight:           primary_name = "nesw-resize";       fallback_name = nullptr;       break;
        case Type::SizeAll:                primary_name = "fleur";             fallback_name = "all-scroll";  break;
        case Type::Cross:                  primary_name = "crosshair";         fallback_name = "cross";       break;
        case Type::Help:                   primary_name = "question_arrow";    fallback_name = "help";        break;
        case Type::NotAllowed:             primary_name = "pirate";            fallback_name = "not-allowed"; break;
        case Type::TypeCount:              break; // sentinel, not a real cursor type
    }
    if (!primary_name) {
        return false;
    }

    // One process-wide connection: loading a window's cursors means 21 lookups,
    // and opening/closing a Display per type is pure round-trip waste.
    static Display* display = XOpenDisplay(nullptr);
    if (!display) {
        return false;
    }
    const char* theme = XcursorGetTheme(display);
    XcursorImage* image = XcursorLibraryLoadImage(primary_name, theme, 0);
    if (!image && fallback_name != nullptr) {
        image = XcursorLibraryLoadImage(fallback_name, theme, 0);
    }
    if (!image) {
        return false;
    }
    out_hotspot_x = static_cast<uint32_t>(image->xhot);
    out_hotspot_y = static_cast<uint32_t>(image->yhot);

    // XcursorPixel is ARGB32 in native byte order; on the little-endian
    // targets of this port that is B,G,R,A per pixel in memory, so swap R and
    // B like the Win32 DIB path above.
    const int width = static_cast<int>(image->width);
    const int height = static_cast<int>(image->height);
    out_pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, 0);
    const unsigned char* src = reinterpret_cast<const unsigned char*>(image->pixels);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + x) * 4;
            out_pixels[idx + 0] = src[idx + 0];
            out_pixels[idx + 1] = src[idx + 1];
            out_pixels[idx + 2] = src[idx + 2];
            out_pixels[idx + 3] = src[idx + 3];
            std::swap(out_pixels[idx + 0], out_pixels[idx + 2]);
        }
    }
    XcursorImageDestroy(image);
    out_width = static_cast<uint32_t>(width);
    out_height = static_cast<uint32_t>(height);
    return true;
#else
    (void)type;
    (void)out_pixels;
    (void)out_width;
    (void)out_height;
    (void)out_hotspot_x;
    (void)out_hotspot_y;
    return false;
#endif
}

Cursor::Cursor() { }

Cursor::~Cursor() {
    release();
}

void Cursor::release() {
    if (m_glfw_cursor) {
        glfwDestroyCursor(m_glfw_cursor);
        m_glfw_cursor = nullptr;
    }
}

bool Cursor::loadFromSystem(Type type) {
    GLFWcursor* glfw_cursor = nullptr;

#ifdef _WIN32
    // Types without a GLFW standard shape are copied from the native
    // Win32 system cursors.
    switch (type) {
        case Type::ArrowWait:
            createSystemCursorWin32((DWORD)(uintptr_t)IDC_APPSTARTING, &glfw_cursor);
            break;
        case Type::Wait:
            createSystemCursorWin32((DWORD)(uintptr_t)IDC_WAIT, &glfw_cursor);
            break;
        case Type::Help:
            createSystemCursorWin32((DWORD)(uintptr_t)IDC_HELP, &glfw_cursor);
            break;
        default:
            break;
    }
#elif defined(__linux__)
    // The X cursor theme has real bitmaps for every type (including the
    // diagonal and not-allowed shapes that have no GLFW standard shape), so
    // prefer it over the standard-shape fallback below.
    {
        std::vector<unsigned char> pixels;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t hotspot_x = 0;
        uint32_t hotspot_y = 0;
        if (loadSystemPixels(type, pixels, width, height, hotspot_x, hotspot_y)) {
            GLFWimage image = {};
            image.width = static_cast<int>(width);
            image.height = static_cast<int>(height);
            image.pixels = pixels.data();
            glfw_cursor = glfwCreateCursor(
                &image,
                static_cast<int>(hotspot_x),
                static_cast<int>(hotspot_y)
            );
        }
    }
#endif

    if (!glfw_cursor) {
        // Fallback for a failed load: GLFW standard shapes for the 18 common
        // types. On Linux the themed bitmaps cover all 21 types, so this only
        // triggers when the theme lookup failed.
        int glfw_type = GLFW_ARROW_CURSOR;
        switch (type) {
            case Type::Arrow:                   glfw_type = GLFW_ARROW_CURSOR;         break;
            case Type::Text:                    glfw_type = GLFW_IBEAM_CURSOR;         break;
            case Type::Hand:                    glfw_type = GLFW_POINTING_HAND_CURSOR; break;
            case Type::SizeHorizontal:          glfw_type = GLFW_RESIZE_EW_CURSOR;     break;
            case Type::SizeVertical:            glfw_type = GLFW_RESIZE_NS_CURSOR;     break;
            case Type::SizeTopLeftBottomRight:  glfw_type = GLFW_RESIZE_NWSE_CURSOR;   break;
            case Type::SizeBottomLeftTopRight:  glfw_type = GLFW_RESIZE_NESW_CURSOR;   break;
            case Type::SizeLeft:                glfw_type = GLFW_RESIZE_EW_CURSOR;     break;
            case Type::SizeRight:               glfw_type = GLFW_RESIZE_EW_CURSOR;     break;
            case Type::SizeTop:                 glfw_type = GLFW_RESIZE_NS_CURSOR;     break;
            case Type::SizeBottom:              glfw_type = GLFW_RESIZE_NS_CURSOR;     break;
            case Type::SizeTopLeft:             glfw_type = GLFW_RESIZE_NWSE_CURSOR;   break;
            case Type::SizeBottomRight:         glfw_type = GLFW_RESIZE_NWSE_CURSOR;   break;
            case Type::SizeBottomLeft:          glfw_type = GLFW_RESIZE_NESW_CURSOR;   break;
            case Type::SizeTopRight:            glfw_type = GLFW_RESIZE_NESW_CURSOR;   break;
            case Type::SizeAll:                 glfw_type = GLFW_RESIZE_ALL_CURSOR;    break;
            case Type::Cross:                   glfw_type = GLFW_CROSSHAIR_CURSOR;     break;
            case Type::NotAllowed:              glfw_type = GLFW_NOT_ALLOWED_CURSOR;   break;
            default:                            break;
        }
        glfw_cursor = glfwCreateStandardCursor(glfw_type);
        // Some standard shapes (resize NWSE/NESE, not-allowed) are unavailable
        // on minimal X11 servers; fall back to the arrow so loadFromSystem
        // always yields a usable cursor (the 3 special types already rely on
        // this same arrow fallback via the default case).
        if (!glfw_cursor) {
            glfw_cursor = glfwCreateStandardCursor(GLFW_ARROW_CURSOR);
        }
    }

    if (m_glfw_cursor) {
        glfwDestroyCursor(m_glfw_cursor);
    }

    m_glfw_cursor = glfw_cursor;
    return m_glfw_cursor != nullptr;
}

bool Cursor::loadFromPixels(const unsigned char* pixels, Vector2u size, Vector2u hotspot) {
    if (!pixels || size.x == 0 || size.y == 0) {
        return false;
    }

    if (m_glfw_cursor) {
        glfwDestroyCursor(m_glfw_cursor);
    }

    GLFWimage image = {};
    image.width = size.x;
    image.height = size.y;
    image.pixels = const_cast<unsigned char*>(pixels);

    m_glfw_cursor = glfwCreateCursor(&image, hotspot.x, hotspot.y);
    return m_glfw_cursor != nullptr;
}

}
