#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0603
#endif
#ifndef WINVER
#define WINVER _WIN32_WINNT
#endif
#ifndef _WIN32_IE
#define _WIN32_IE 0x0600
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shlobj.h>
#include <richedit.h>
#include <cwchar>
#include <tlhelp32.h>
#include <cstdint>
#include <climits>
#include <cstring>
#include <cmath>
#include <map>
#include <deque>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include "lua_module_api.h"

static const LuaApi* g_api = nullptr;
static HINSTANCE g_instance = nullptr;
static constexpr wchar_t GUI_CLASS[] = L"LuaRuntime.FullGui.Window.1";
static constexpr wchar_t CANVAS_CLASS[] = L"LuaRuntime.FullGui.Canvas.1";
static constexpr int REGISTRY_INDEX = LUA_MODULE_REGISTRYINDEX;

struct SizeConstraints {
    bool hasMinimum = false;
    bool hasMaximum = false;
    SIZE minimum{0, 0};
    SIZE maximum{0, 0};
};
struct ColorState {
    COLORREF text = RGB(0, 0, 0);
    COLORREF background = RGB(255, 255, 255);
    HBRUSH brush = nullptr;
};
struct GuiContext {
    lua_State* state = nullptr;
    int nextControlId = 1000;
    std::set<HWND> windows;
    std::map<std::pair<std::uintptr_t, std::string>, int> callbacks;
    std::map<std::uintptr_t, ColorState> colors;
    std::map<std::uintptr_t, HFONT> fonts;
    std::map<std::uintptr_t, HICON> icons;
    std::map<std::uintptr_t, HBITMAP> bitmaps;
    std::map<std::uintptr_t, SizeConstraints> sizeConstraints;
    std::set<HMENU> menus;
    HMODULE richEditModule = nullptr;
    std::deque<std::wstring> tooltipStrings;
};
static GuiContext g_ctx;
static HDC g_paintDC = nullptr;
static HWND g_paintWindow = nullptr;

template <typename Function>
static Function getProcAddressSafe(HMODULE module, const char* name) {
    FARPROC address = module ? GetProcAddress(module, name) : nullptr;
    Function function = nullptr;
    static_assert(sizeof(function) == sizeof(address), "Windows function pointer sizes must match");
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

static const LuaApi* findApi() {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) return nullptr;
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    const LuaApi* result = nullptr;
    if (Module32FirstW(snapshot, &entry)) {
        do {
            auto getter = getProcAddressSafe<LuaRuntimeGetApiFn>(entry.hModule, "LuaRuntime_GetLuaAPI");
            if (!getter) getter = getProcAddressSafe<LuaRuntimeGetApiFn>(entry.hModule, "_LuaRuntime_GetLuaAPI");
            if (getter) { result = getter(); if (result) break; }
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}

static std::wstring utf8ToWide(const char* text, std::size_t length) {
    if (!text || length == 0 || length > static_cast<std::size_t>(INT_MAX)) return {};
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text,
                                    static_cast<int>(length), nullptr, 0);
    if (count <= 0) return {};
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text,
                             static_cast<int>(length), result.data(), count)) return {};
    return result;
}
static std::string wideToUtf8(const wchar_t* text, int length = -1) {
    if (!text) return {};
    int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, length,
                                    nullptr, 0, nullptr, nullptr);
    if (count <= 0) return {};
    std::string result(static_cast<std::size_t>(count), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, length,
                             result.data(), count, nullptr, nullptr)) return {};
    if (length == -1 && !result.empty()) result.pop_back();
    return result;
}
static std::uintptr_t keyOf(HWND hwnd) { return reinterpret_cast<std::uintptr_t>(hwnd); }
static HWND getHandle(lua_State* L, int index) {
    return reinterpret_cast<HWND>(g_api->touserdata(L, index));
}
static double numberAt(lua_State* L, int index) {
    double value = g_api->checknumber(L, index);
    if (!std::isfinite(value)) return g_api->error(L, "gui: numeric argument must be finite"), 0.0;
    return value;
}
static bool optionalNumber(lua_State* L, int index, double& value) {
    int valid = 0;
    value = g_api->tonumberx(L, index, &valid);
    return valid && std::isfinite(value);
}
static std::wstring stringAt(lua_State* L, int index) {
    std::size_t length = 0;
    const char* text = g_api->checklstring(L, index, &length);
    return utf8ToWide(text, length);
}
static void pushHandle(lua_State* L, HWND hwnd) { g_api->pushlightuserdata(L, hwnd); }
static bool classIs(HWND hwnd, const wchar_t* expected) {
    if (!IsWindow(hwnd)) return false;
    wchar_t name[128]{};
    int length = GetClassNameW(hwnd, name, static_cast<int>(sizeof(name) / sizeof(name[0])));
    return length > 0 && _wcsicmp(name, expected) == 0;
}
static BOOL CALLBACK resizeStatusBarChild(HWND child, LPARAM) {
    if (classIs(child, STATUSCLASSNAMEW)) SendMessageW(child, WM_SIZE, 0, 0);
    return TRUE;
}
static COLORREF colorFromInteger(lua_Integer value) {
    unsigned long v = static_cast<unsigned long>(value);
    return RGB((v >> 16) & 255, (v >> 8) & 255, v & 255);
}
static int intAt(lua_State* L, int index) {
    const double value = numberAt(L, index);
    if (std::floor(value) != value || value < static_cast<double>(INT_MIN) ||
        value > static_cast<double>(INT_MAX)) {
        g_api->error(L, "gui: argument %d must be a 32-bit integer", index);
        return 0;
    }
    return static_cast<int>(value);
}
static std::uint32_t uint32At(lua_State* L, int index) {
    const double value = numberAt(L, index);
    if (std::floor(value) != value || value < 0.0 || value > 4294967295.0) {
        g_api->error(L, "gui: argument %d must be an unsigned 32-bit integer", index);
        return 0;
    }
    return static_cast<std::uint32_t>(value);
}
static WORD wordAt(lua_State* L, int index) {
    const double value = numberAt(L, index);
    if (std::floor(value) != value || value < 0.0 || value > 65535.0) {
        g_api->error(L, "gui: argument %d must be an unsigned 16-bit integer", index);
        return 0;
    }
    return static_cast<WORD>(value);
}
static int indexAt(lua_State* L, int index) {
    int value = intAt(L, index);
    if (value < 1) {
        g_api->error(L, "gui: argument %d must be a one-based index", index);
        return 0;
    }
    return value - 1;
}
static COLORREF colorAt(lua_State* L, int index) {
    const std::uint32_t value = uint32At(L, index);
    if (value > 0xFFFFFFu) {
        g_api->error(L, "gui: color must be 0xRRGGBB (0..16777215)");
        return RGB(0, 0, 0);
    }
    return colorFromInteger(static_cast<lua_Integer>(value));
}
static void addFunction(lua_State* L, const char* name, lua_CFunction function) {
    g_api->pushcclosure(L, function, 0);
    g_api->setfield(L, -2, name);
}
static void addConstant(lua_State* L, const char* name, lua_Integer value) {
    g_api->pushinteger(L, value);
    g_api->setfield(L, -2, name);
}

static void debugCallbackError(lua_State* L) {
    std::size_t length = 0;
    const char* error = g_api->tolstring(L, -1, &length);
    std::string line = "[gui callback] ";
    if (error) line.append(error, length);
    else line += "unknown Lua callback error";
    line += "\r\n";
    OutputDebugStringA(line.c_str());
}
static void callEvent(HWND target, const char* event, const std::vector<lua_Integer>& args = {}) {
    if (!g_ctx.state || !g_api || !target) return;
    auto it = g_ctx.callbacks.find({keyOf(target), event});
    if (it == g_ctx.callbacks.end()) return;
    lua_State* L = g_ctx.state;
    int oldTop = g_api->gettop(L);
    g_api->rawgeti(L, REGISTRY_INDEX, it->second);
    pushHandle(L, target);
    for (lua_Integer value : args) g_api->pushinteger(L, value);
    int status = g_api->pcallk(L, static_cast<int>(1 + args.size()), 0, 0, 0, nullptr);
    if (status != 0) debugCallbackError(L);
    g_api->settop(L, oldTop);
}
static void callEventWithHandle(HWND target, const char* event, void* value) {
    if (!g_ctx.state || !g_api || !target) return;
    auto it = g_ctx.callbacks.find({keyOf(target), event});
    if (it == g_ctx.callbacks.end()) return;
    lua_State* L = g_ctx.state;
    int oldTop = g_api->gettop(L);
    g_api->rawgeti(L, REGISTRY_INDEX, it->second);
    pushHandle(L, target);
    if (value) g_api->pushlightuserdata(L, value); else g_api->pushnil(L);
    int status = g_api->pcallk(L, 2, 0, 0, 0, nullptr);
    if (status != 0) debugCallbackError(L);
    g_api->settop(L, oldTop);
}

static void callDropFiles(HWND target, HDROP drop) {
    if (!g_ctx.state || !g_api || !target || !drop) return;
    auto it = g_ctx.callbacks.find({keyOf(target), "dropFiles"});
    if (it == g_ctx.callbacks.end()) return;

    const UINT count = DragQueryFileW(drop, 0xFFFFFFFFu, nullptr, 0);
    lua_State* L = g_ctx.state;
    const int oldTop = g_api->gettop(L);
    g_api->rawgeti(L, REGISTRY_INDEX, it->second);
    pushHandle(L, target);
    g_api->createtable(L, static_cast<int>(count), 0);
    for (UINT i = 0; i < count; ++i) {
        const UINT length = DragQueryFileW(drop, i, nullptr, 0);
        std::vector<wchar_t> buffer(static_cast<std::size_t>(length) + 1, L'\0');
        if (!DragQueryFileW(drop, i, buffer.data(), length + 1)) continue;
        const std::string path = wideToUtf8(buffer.data());
        g_api->pushlstring(L, path.data(), path.size());
        g_api->rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    const int status = g_api->pcallk(L, 2, 0, 0, 0, nullptr);
    if (status != 0) debugCallbackError(L);
    g_api->settop(L, oldTop);
}

static bool callCloseEvent(HWND target) {
    if (!g_ctx.state || !g_api || !target) return true;
    auto it = g_ctx.callbacks.find({keyOf(target), "close"});
    if (it == g_ctx.callbacks.end()) return true;

    lua_State* L = g_ctx.state;
    const int oldTop = g_api->gettop(L);
    g_api->rawgeti(L, REGISTRY_INDEX, it->second);
    pushHandle(L, target);
    const int status = g_api->pcallk(L, 1, 1, 0, 0, nullptr);
    bool allowClose = true;
    if (status != 0) {
        debugCallbackError(L);
    } else if (g_api->type(L, -1) == 1 && !g_api->toboolean(L, -1)) {
        // Returning boolean false from onClose cancels the close request.
        allowClose = false;
    }
    g_api->settop(L, oldTop);
    return allowClose;
}

static bool setEvent(HWND target, const std::string& event, lua_State* L, int functionIndex) {
    if (!target || !IsWindow(target) || g_api->type(L, functionIndex) != LUA_MODULE_TFUNCTION) return false;
    auto key = std::make_pair(keyOf(target), event);
    auto old = g_ctx.callbacks.find(key);
    if (old != g_ctx.callbacks.end()) {
        g_api->unref(L, REGISTRY_INDEX, old->second);
        g_ctx.callbacks.erase(old);
    }
    g_api->pushvalue(L, functionIndex);
    g_ctx.callbacks.emplace(key, g_api->ref(L, REGISTRY_INDEX));
    return true;
}
static void releaseWindowData(HWND hwnd) {
    if (!g_api || !g_ctx.state) return;
    const std::uintptr_t key = keyOf(hwnd);
    for (auto it = g_ctx.callbacks.begin(); it != g_ctx.callbacks.end();) {
        if (it->first.first == key) {
            g_api->unref(g_ctx.state, REGISTRY_INDEX, it->second);
            it = g_ctx.callbacks.erase(it);
        } else ++it;
    }
    auto color = g_ctx.colors.find(key);
    if (color != g_ctx.colors.end()) {
        if (color->second.brush) DeleteObject(color->second.brush);
        g_ctx.colors.erase(color);
    }
    auto font = g_ctx.fonts.find(key);
    if (font != g_ctx.fonts.end()) { if (font->second) DeleteObject(font->second); g_ctx.fonts.erase(font); }
    auto icon = g_ctx.icons.find(key);
    if (icon != g_ctx.icons.end()) { if (icon->second) DestroyIcon(icon->second); g_ctx.icons.erase(icon); }
    auto bitmap = g_ctx.bitmaps.find(key);
    if (bitmap != g_ctx.bitmaps.end()) { if (bitmap->second) DeleteObject(bitmap->second); g_ctx.bitmaps.erase(bitmap); }
    g_ctx.sizeConstraints.erase(key);
}

static LRESULT CALLBACK childSubclassProc(HWND hwnd, UINT message, WPARAM wParam,
                                           LPARAM lParam, UINT_PTR subclassId, DWORD_PTR) {
    switch (message) {
        case WM_KEYDOWN: callEvent(hwnd, "keyDown", {static_cast<lua_Integer>(wParam)}); break;
        case WM_KEYUP: callEvent(hwnd, "keyUp", {static_cast<lua_Integer>(wParam)}); break;
        case WM_SYSKEYDOWN: callEvent(hwnd, "sysKeyDown", {static_cast<lua_Integer>(wParam)}); break;
        case WM_SYSKEYUP: callEvent(hwnd, "sysKeyUp", {static_cast<lua_Integer>(wParam)}); break;
        case WM_CHAR: callEvent(hwnd, "char", {static_cast<lua_Integer>(wParam)}); break;
        case WM_LBUTTONDBLCLK: callEvent(hwnd, "doubleClick", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 1}); break;
        case WM_RBUTTONDBLCLK: callEvent(hwnd, "doubleClick", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 2}); break;
        case WM_MBUTTONDBLCLK: callEvent(hwnd, "doubleClick", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 3}); break;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd, &point);
            const char* event = message == WM_MOUSEWHEEL ? "mouseWheel" : "mouseHWheel";
            callEvent(hwnd, event, {point.x, point.y, GET_WHEEL_DELTA_WPARAM(wParam)});
            break;
        }
        case WM_LBUTTONDOWN: callEvent(hwnd, "mouseDown", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 1}); break;
        case WM_RBUTTONDOWN: callEvent(hwnd, "mouseDown", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 2}); break;
        case WM_MBUTTONDOWN: callEvent(hwnd, "mouseDown", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 3}); break;
        case WM_LBUTTONUP: callEvent(hwnd, "mouseUp", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 1}); break;
        case WM_RBUTTONUP: callEvent(hwnd, "mouseUp", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 2}); break;
        case WM_MBUTTONUP: callEvent(hwnd, "mouseUp", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 3}); break;
        case WM_MOUSEMOVE: callEvent(hwnd, "mouseMove", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}); break;
        case WM_HOTKEY:
            callEvent(hwnd, "hotKey", {static_cast<lua_Integer>(wParam),
                static_cast<lua_Integer>(LOWORD(lParam)), static_cast<lua_Integer>(HIWORD(lParam))});
            break;
        case WM_DROPFILES: {
            HDROP drop = reinterpret_cast<HDROP>(wParam);
            callDropFiles(hwnd, drop);
            DragFinish(drop);
            return 0;
        }
        case WM_SETFOCUS: callEvent(hwnd, "focus", {1}); break;
        case WM_KILLFOCUS: callEvent(hwnd, "blur", {0}); break;
        case WM_NCDESTROY:
            RemoveWindowSubclass(hwnd, childSubclassProc, subclassId);
            releaseWindowData(hwnd);
            break;
    }
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

static bool ensureWindowClasses() {
    if (!g_instance) g_instance = GetModuleHandleW(nullptr);
    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_WIN95_CLASSES | ICC_BAR_CLASSES | ICC_TAB_CLASSES |
                    ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES | ICC_DATE_CLASSES |
                    ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&controls);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    if (!GetClassInfoExW(g_instance, GUI_CLASS, &wc)) {
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        wc.lpfnWndProc = nullptr; // Set below after forward declaration.
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = GUI_CLASS;
        extern LRESULT CALLBACK guiWindowProc(HWND, UINT, WPARAM, LPARAM);
        wc.lpfnWndProc = guiWindowProc;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    }
    if (!GetClassInfoExW(g_instance, CANVAS_CLASS, &wc)) {
        wc = {};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
        extern LRESULT CALLBACK guiWindowProc(HWND, UINT, WPARAM, LPARAM);
        wc.lpfnWndProc = guiWindowProc;
        wc.hInstance = g_instance;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        wc.lpszClassName = CANVAS_CLASS;
        if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    }
    return true;
}

static void callNotifyEvent(HWND target, const NMHDR* header) {
    if (!g_ctx.state || !g_api || !target || !header) return;
    const std::int32_t code = static_cast<std::int32_t>(header->code);
    const std::string event = "notify:" + std::to_string(code);
    auto it = g_ctx.callbacks.find({keyOf(target), event});
    if (it == g_ctx.callbacks.end()) return;
    lua_State* L = g_ctx.state;
    const int oldTop = g_api->gettop(L);
    g_api->rawgeti(L, REGISTRY_INDEX, it->second);
    pushHandle(L, target);
    pushHandle(L, header->hwndFrom);
    g_api->pushinteger(L, static_cast<lua_Integer>(code));
    g_api->pushinteger(L, static_cast<lua_Integer>(header->idFrom));
    const int status = g_api->pcallk(L, 4, 0, 0, 0, nullptr);
    if (status != 0) debugCallbackError(L);
    g_api->settop(L, oldTop);
}

LRESULT CALLBACK guiWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_GETMINMAXINFO: {
            const LRESULT defaultResult = DefWindowProcW(hwnd, message, wParam, lParam);
            auto it = g_ctx.sizeConstraints.find(keyOf(hwnd));
            if (it != g_ctx.sizeConstraints.end()) {
                auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
                if (info) {
                    if (it->second.hasMinimum) info->ptMinTrackSize = {it->second.minimum.cx, it->second.minimum.cy};
                    if (it->second.hasMaximum) info->ptMaxTrackSize = {it->second.maximum.cx, it->second.maximum.cy};
                }
            }
            return defaultResult;
        }
        case WM_COMMAND: {
            HWND control = reinterpret_cast<HWND>(lParam);
            if (control && IsWindow(control)) {
                if (classIs(control, TOOLBARCLASSNAMEW) && HIWORD(wParam) == 0) {
                    const lua_Integer commandId = static_cast<lua_Integer>(LOWORD(wParam));
                    callEvent(hwnd, "command", {commandId});
                    callEvent(hwnd, "menu", {commandId});
                    callEvent(hwnd, (std::string("command:") + std::to_string(commandId)).c_str(), {commandId});
                    callEvent(control, "command", {commandId});
                    callEvent(control, (std::string("command:") + std::to_string(commandId)).c_str(), {commandId});
                    return 0;
                }
                const UINT notification = HIWORD(wParam);
                // CBN_SELCHANGE and LBN_SELCHANGE share the same numeric value.
                // Determine the originating control class before decoding its notification.
                if (classIs(control, L"COMBOBOX")) {
                    if (notification == CBN_SELCHANGE) {
                        LRESULT index = SendMessageW(control, CB_GETCURSEL, 0, 0);
                        callEvent(control, "select", {static_cast<lua_Integer>(index + 1)});
                        callEvent(control, "change", {static_cast<lua_Integer>(index + 1)});
                    } else if (notification == CBN_EDITCHANGE) {
                        callEvent(control, "change");
                    }
                } else if (classIs(control, L"LISTBOX")) {
                    if (notification == LBN_SELCHANGE) {
                        LRESULT index = SendMessageW(control, LB_GETCURSEL, 0, 0);
                        callEvent(control, "select", {static_cast<lua_Integer>(index + 1)});
                        callEvent(control, "change", {static_cast<lua_Integer>(index + 1)});
                    } else if (notification == LBN_DBLCLK) {
                        callEvent(control, "doubleClick");
                    }
                } else {
                    switch (notification) {
                        case BN_CLICKED:
                            callEvent(control, "click");
                            {
                                LONG_PTR style = GetWindowLongPtrW(control, GWL_STYLE);
                                if ((style & BS_TYPEMASK) == BS_AUTOCHECKBOX || (style & BS_TYPEMASK) == BS_AUTORADIOBUTTON ||
                                    (style & BS_TYPEMASK) == BS_CHECKBOX || (style & BS_TYPEMASK) == BS_RADIOBUTTON)
                                    callEvent(control, "change", {SendMessageW(control, BM_GETCHECK, 0, 0)});
                            }
                            break;
                        case EN_CHANGE: callEvent(control, "change"); break;
                        case EN_UPDATE: callEvent(control, "input"); break;
                    }
                }
            } else {
                const lua_Integer commandId = static_cast<lua_Integer>(LOWORD(wParam));
                callEvent(hwnd, "command", {commandId});
                callEvent(hwnd, "menu", {commandId});
                callEvent(hwnd, (std::string("command:") + std::to_string(commandId)).c_str(), {commandId});
            }
            return 0;
        }
        case WM_NOTIFY: {
            auto* header = reinterpret_cast<NMHDR*>(lParam);
            if (header && header->hwndFrom) {
                callNotifyEvent(hwnd, header);
                if (header->code == TCN_SELCHANGE) {
                    int index = TabCtrl_GetCurSel(header->hwndFrom);
                    callEvent(header->hwndFrom, "select", {static_cast<lua_Integer>(index + 1)});
                } else if (header->code == LVN_ITEMCHANGED) {
                    auto* change = reinterpret_cast<NMLISTVIEW*>(lParam);
                    if ((change->uNewState & LVIS_SELECTED) != 0)
                        callEvent(header->hwndFrom, "select", {static_cast<lua_Integer>(change->iItem + 1)});
                } else if (header->code == NM_DBLCLK || header->code == LVN_ITEMACTIVATE) {
                    callEvent(header->hwndFrom, "doubleClick");
                } else if (header->code == NM_CLICK) {
                    callEvent(header->hwndFrom, "click");
                } else if (header->code == TVN_SELCHANGEDW) {
                    auto* change = reinterpret_cast<NMTREEVIEWW*>(lParam);
                    callEventWithHandle(header->hwndFrom, "select", change ? change->itemNew.hItem : nullptr);
                } else if (header->code == UDN_DELTAPOS) {
                    auto* delta = reinterpret_cast<NMUPDOWN*>(lParam);
                    if (delta) callEvent(header->hwndFrom, "change", {delta->iPos + delta->iDelta});
                } else if (header->code == DTN_DATETIMECHANGE) {
                    auto* change = reinterpret_cast<NMDATETIMECHANGE*>(lParam);
                    if (change) callEvent(header->hwndFrom, "change", {change->dwFlags});
                } else if (header->code == IPN_FIELDCHANGED) {
                    auto* change = reinterpret_cast<NMIPADDRESS*>(lParam);
                    if (change) callEvent(header->hwndFrom, "change", {change->iField});
                } else if (header->code == TVN_ITEMEXPANDEDW) {
                    auto* change = reinterpret_cast<NMTREEVIEWW*>(lParam);
                    if (change) callEventWithHandle(header->hwndFrom, "expand", change->itemNew.hItem);
                }
            }
            break;
        }
        case WM_HSCROLL:
        case WM_VSCROLL: {
            HWND control = reinterpret_cast<HWND>(lParam);
            if (control && classIs(control, TRACKBAR_CLASSW)) {
                callEvent(control, "change", {static_cast<lua_Integer>(SendMessageW(control, TBM_GETPOS, 0, 0))});
            } else if (control) {
                callEvent(control, "scroll", {static_cast<lua_Integer>(LOWORD(wParam)),
                    static_cast<lua_Integer>(HIWORD(wParam))});
                callEvent(hwnd, "scroll", {static_cast<lua_Integer>(LOWORD(wParam)),
                    static_cast<lua_Integer>(HIWORD(wParam))});
            } else {
                callEvent(hwnd, "scroll", {static_cast<lua_Integer>(LOWORD(wParam)),
                    static_cast<lua_Integer>(HIWORD(wParam))});
            }
            break;
        }
        case WM_SIZE:
            EnumChildWindows(hwnd, resizeStatusBarChild, 0);
            callEvent(hwnd, "resize", {LOWORD(lParam), HIWORD(lParam)});
            break;
        case WM_TIMER:
            callEvent(hwnd, "timer", {static_cast<lua_Integer>(wParam)});
            break;
        case WM_HOTKEY:
            callEvent(hwnd, "hotKey", {static_cast<lua_Integer>(wParam),
                static_cast<lua_Integer>(LOWORD(lParam)), static_cast<lua_Integer>(HIWORD(lParam))});
            break;
        case WM_DROPFILES: {
            HDROP drop = reinterpret_cast<HDROP>(wParam);
            callDropFiles(hwnd, drop);
            DragFinish(drop);
            return 0;
        }
        case WM_KEYDOWN: callEvent(hwnd, "keyDown", {static_cast<lua_Integer>(wParam)}); break;
        case WM_KEYUP: callEvent(hwnd, "keyUp", {static_cast<lua_Integer>(wParam)}); break;
        case WM_SYSKEYDOWN: callEvent(hwnd, "sysKeyDown", {static_cast<lua_Integer>(wParam)}); break;
        case WM_SYSKEYUP: callEvent(hwnd, "sysKeyUp", {static_cast<lua_Integer>(wParam)}); break;
        case WM_CHAR: callEvent(hwnd, "char", {static_cast<lua_Integer>(wParam)}); break;
        case WM_LBUTTONDBLCLK: callEvent(hwnd, "doubleClick", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 1}); break;
        case WM_RBUTTONDBLCLK: callEvent(hwnd, "doubleClick", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 2}); break;
        case WM_MBUTTONDBLCLK: callEvent(hwnd, "doubleClick", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 3}); break;
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd, &point);
            const char* event = message == WM_MOUSEWHEEL ? "mouseWheel" : "mouseHWheel";
            callEvent(hwnd, event, {point.x, point.y, GET_WHEEL_DELTA_WPARAM(wParam)});
            break;
        }
        case WM_LBUTTONDOWN: callEvent(hwnd, "mouseDown", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 1}); break;
        case WM_RBUTTONDOWN: callEvent(hwnd, "mouseDown", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 2}); break;
        case WM_MBUTTONDOWN: callEvent(hwnd, "mouseDown", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 3}); break;
        case WM_LBUTTONUP: callEvent(hwnd, "mouseUp", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 1}); break;
        case WM_RBUTTONUP: callEvent(hwnd, "mouseUp", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), 2}); break;
        case WM_MOUSEMOVE: callEvent(hwnd, "mouseMove", {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)}); break;
        case WM_SETFOCUS: callEvent(hwnd, "focus", {1}); break;
        case WM_KILLFOCUS: callEvent(hwnd, "blur", {0}); break;
        case WM_ERASEBKGND: {
            auto it = g_ctx.colors.find(keyOf(hwnd));
            if (it != g_ctx.colors.end() && it->second.brush) {
                RECT rect{}; GetClientRect(hwnd, &rect);
                FillRect(reinterpret_cast<HDC>(wParam), &rect, it->second.brush);
                return 1;
            }
            break;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORBTN: {
            HWND control = reinterpret_cast<HWND>(lParam);
            auto it = g_ctx.colors.find(keyOf(control));
            if (it != g_ctx.colors.end()) {
                SetTextColor(reinterpret_cast<HDC>(wParam), it->second.text);
                SetBkColor(reinterpret_cast<HDC>(wParam), it->second.background);
                return reinterpret_cast<LRESULT>(it->second.brush);
            }
            break;
        }
        case WM_PAINT: {
            wchar_t cls[64]{};
            GetClassNameW(hwnd, cls, 64);
            if (std::wcscmp(cls, CANVAS_CLASS) == 0) {
                PAINTSTRUCT paint{};
                HDC dc = BeginPaint(hwnd, &paint);
                HDC oldDC = g_paintDC; HWND oldWindow = g_paintWindow;
                g_paintDC = dc; g_paintWindow = hwnd;
                callEvent(hwnd, "paint");
                g_paintDC = oldDC; g_paintWindow = oldWindow;
                EndPaint(hwnd, &paint);
                return 0;
            }
            break;
        }
        case WM_DPICHANGED: {
            const RECT* suggested = reinterpret_cast<const RECT*>(lParam);
            if (suggested) SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                suggested->right - suggested->left, suggested->bottom - suggested->top,
                SWP_NOZORDER | SWP_NOACTIVATE);
            callEvent(hwnd, "dpiChanged", {LOWORD(wParam), HIWORD(wParam)});
            break;
        }
        case WM_CLOSE:
            if (!callCloseEvent(hwnd)) return 0;
            break;
        case WM_DESTROY: {
            callEvent(hwnd, "destroy");
            g_ctx.windows.erase(hwnd);
            bool any = false;
            for (HWND window : g_ctx.windows) if (IsWindow(window)) { any = true; break; }
            if (!any) PostQuitMessage(0);
            releaseWindowData(hwnd);
            break;
        }
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

static int createWindowEx(lua_State* L) {
    std::wstring title = stringAt(L, 1);
    double x = CW_USEDEFAULT, y = CW_USEDEFAULT, w = numberAt(L, 2), h = numberAt(L, 3);
    double temp = 0;
    const bool hasPosition = g_api->gettop(L) >= 5 && optionalNumber(L, 4, temp);
    if (hasPosition) { x = temp; y = numberAt(L, 5); }
    DWORD style = WS_OVERLAPPEDWINDOW;
    DWORD exStyle = 0;
    if (g_api->gettop(L) >= 6 && optionalNumber(L, 6, temp)) {
        if (std::floor(temp) != temp || temp < 0.0 || temp > 4294967295.0)
            return g_api->error(L, "gui.createWindowEx: style must be an unsigned 32-bit integer");
        style = static_cast<DWORD>(static_cast<std::uint32_t>(temp));
    }
    if (g_api->gettop(L) >= 7 && optionalNumber(L, 7, temp)) {
        if (std::floor(temp) != temp || temp < 0.0 || temp > 4294967295.0)
            return g_api->error(L, "gui.createWindowEx: exStyle must be an unsigned 32-bit integer");
        exStyle = static_cast<DWORD>(static_cast<std::uint32_t>(temp));
    }
    if (!std::isfinite(w) || !std::isfinite(h) || std::floor(w) != w || std::floor(h) != h ||
        w < 80 || h < 60 || w > 32767 || h > 32767 ||
        (hasPosition && (std::floor(x) != x || std::floor(y) != y ||
                         x < -32768 || x > 32767 || y < -32768 || y > 32767)))
        return g_api->error(L, "gui.createWindowEx: invalid window dimensions or position");
    HWND ownerOrParent = nullptr;
    if (g_api->gettop(L) >= 8 && g_api->type(L, 8) != 0) {
        ownerOrParent = getHandle(L, 8);
        if (!IsWindow(ownerOrParent)) return g_api->error(L, "gui.createWindowEx: invalid parent/owner handle");
    }
    if (!ensureWindowClasses()) return g_api->error(L, "gui: failed to initialize Win32 window classes");
    SetLastError(ERROR_SUCCESS);
    HWND hwnd = CreateWindowExW(exStyle, GUI_CLASS, title.c_str(), style,
        static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h),
        ownerOrParent, nullptr, g_instance, nullptr);
    if (!hwnd) {
        const DWORD errorCode = GetLastError();
        return g_api->error(L, "gui.createWindow: CreateWindowExW failed (Win32 error %lu)",
                            static_cast<unsigned long>(errorCode));
    }
    g_ctx.windows.insert(hwnd);
    pushHandle(L, hwnd);
    return 1;
}
static int createWindow(lua_State* L) { return createWindowEx(L); }
static int createCanvas(lua_State* L) {
    HWND parent = getHandle(L, 1);
    double x = numberAt(L, 2), y = numberAt(L, 3), w = numberAt(L, 4), h = numberAt(L, 5);
    if (!IsWindow(parent) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) ||
        std::floor(x) != x || std::floor(y) != y || std::floor(w) != w || std::floor(h) != h ||
        x < -32768 || x > 32767 || y < -32768 || y > 32767 || w < 1 || w > 32767 || h < 1 || h > 32767)
        return g_api->error(L, "gui.createCanvas: invalid parent or geometry");
    if (!ensureWindowClasses()) return g_api->error(L, "gui.createCanvas: window classes not initialized");
    HWND hwnd = CreateWindowExW(WS_EX_CLIENTEDGE, CANVAS_CLASS, L"", WS_CHILD | WS_VISIBLE,
        static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h),
        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(g_ctx.nextControlId++)), g_instance, nullptr);
    if (!hwnd) { g_api->pushnil(L); return 1; }
    SetWindowSubclass(hwnd, childSubclassProc, 1, 0);
    pushHandle(L, hwnd);
    return 1;
}

static int createControlImpl(lua_State* L, const wchar_t* className, DWORD style, DWORD exStyle, const char* apiName) {
    HWND parent = getHandle(L, 1);
    std::wstring text = stringAt(L, 2);
    double xv = numberAt(L, 3), yv = numberAt(L, 4), wv = numberAt(L, 5), hv = numberAt(L, 6), optional = 0;
    if (!IsWindow(parent) || !std::isfinite(xv) || !std::isfinite(yv) || !std::isfinite(wv) || !std::isfinite(hv) ||
        std::floor(xv) != xv || std::floor(yv) != yv || std::floor(wv) != wv || std::floor(hv) != hv ||
        xv < -32768 || xv > 32767 || yv < -32768 || yv > 32767 || wv < 1 || wv > 32767 || hv < 1 || hv > 32767)
        return g_api->error(L, "%s: invalid parent or geometry", apiName);
    if (g_api->gettop(L) >= 7 && optionalNumber(L, 7, optional)) {
        if (std::floor(optional) != optional || optional < 0.0 || optional > 4294967295.0)
            return g_api->error(L, "%s: extraStyle must be an unsigned 32-bit integer", apiName);
        style |= static_cast<DWORD>(static_cast<std::uint32_t>(optional));
    }
    if (!ensureWindowClasses()) return g_api->error(L, "%s: common controls initialization failed", apiName);
    int id = g_ctx.nextControlId++;
    HWND child = CreateWindowExW(exStyle, className, text.c_str(), WS_CHILD | WS_VISIBLE | style,
        static_cast<int>(xv), static_cast<int>(yv), static_cast<int>(wv), static_cast<int>(hv),
        parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance, nullptr);
    if (!child) { g_api->pushnil(L); return 1; }
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    SetWindowSubclass(child, childSubclassProc, 1, 0);
    pushHandle(L, child);
    return 1;
}
static int createCustomControl(lua_State* L) {
    HWND parent = getHandle(L, 1);
    std::wstring className = stringAt(L, 2);
    std::wstring text = stringAt(L, 3);
    int x = intAt(L, 4), y = intAt(L, 5), width = intAt(L, 6), height = intAt(L, 7);
    DWORD style = WS_CHILD | WS_VISIBLE;
    DWORD exStyle = 0;
    if (g_api->gettop(L) >= 8) style |= uint32At(L, 8);
    if (g_api->gettop(L) >= 9) exStyle = uint32At(L, 9);
    if (!IsWindow(parent) || className.empty() || width < 1 || height < 1 ||
        x < -32768 || x > 32767 || y < -32768 || y > 32767 || width > 32767 || height > 32767)
        return g_api->error(L, "gui.createCustomControl: invalid parent, class name, or geometry");
    if (!ensureWindowClasses()) return g_api->error(L, "gui.createCustomControl: common controls initialization failed");
    HWND child = CreateWindowExW(exStyle, className.c_str(), text.c_str(), style,
        x, y, width, height, parent,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(g_ctx.nextControlId++)), g_instance, nullptr);
    if (!child) { g_api->pushnil(L); return 1; }
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    SetWindowSubclass(child, childSubclassProc, 1, 0);
    pushHandle(L, child);
    return 1;
}

#define CONTROL_FACTORY(fn, cls, style, exstyle) \
    static int fn(lua_State* L) { return createControlImpl(L, cls, style, exstyle, #fn); }
CONTROL_FACTORY(createButton, L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, 0)
CONTROL_FACTORY(createDefaultButton, L"BUTTON", BS_DEFPUSHBUTTON | WS_TABSTOP, 0)
CONTROL_FACTORY(createLabel, L"STATIC", SS_LEFT, 0)
CONTROL_FACTORY(createEdit, L"EDIT", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createMultilineEdit, L"EDIT", WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createPasswordEdit, L"EDIT", WS_BORDER | ES_PASSWORD | ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createCheckBox, L"BUTTON", BS_AUTOCHECKBOX | WS_TABSTOP, 0)
CONTROL_FACTORY(createRadioButton, L"BUTTON", BS_AUTORADIOBUTTON | WS_TABSTOP, 0)
CONTROL_FACTORY(createGroupBox, L"BUTTON", BS_GROUPBOX, 0)
CONTROL_FACTORY(createComboBox, WC_COMBOBOXW, CBS_DROPDOWNLIST | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createEditableComboBox, WC_COMBOBOXW, CBS_DROPDOWN | CBS_AUTOHSCROLL | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createListBox, L"LISTBOX", LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createProgressBar, PROGRESS_CLASSW, PBS_SMOOTH, 0)
CONTROL_FACTORY(createTrackBar, TRACKBAR_CLASSW, TBS_AUTOTICKS | WS_TABSTOP, 0)
CONTROL_FACTORY(createTabControl, WC_TABCONTROLW, TCS_TABS | WS_TABSTOP, 0)
CONTROL_FACTORY(createListView, WC_LISTVIEWW, LVS_REPORT | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createTreeView, WC_TREEVIEWW, TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createDateTime, DATETIMEPICK_CLASSW, DTS_SHORTDATEFORMAT | WS_TABSTOP, 0)
CONTROL_FACTORY(createMonthCalendar, MONTHCAL_CLASSW, MCS_DAYSTATE, 0)
CONTROL_FACTORY(createUpDown, UPDOWN_CLASSW, UDS_ALIGNRIGHT | UDS_ARROWKEYS, 0)
CONTROL_FACTORY(createIPAddress, WC_IPADDRESSW, WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createHotKey, HOTKEY_CLASSW, WS_TABSTOP, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createScrollBar, L"SCROLLBAR", SBS_HORZ | WS_TABSTOP, 0)
CONTROL_FACTORY(createPicture, L"STATIC", SS_BITMAP | SS_CENTERIMAGE, WS_EX_CLIENTEDGE)
CONTROL_FACTORY(createIconView, L"STATIC", SS_ICON | SS_CENTERIMAGE, 0)
#undef CONTROL_FACTORY

static int createStatusBar(lua_State* L) {
    HWND parent = getHandle(L, 1);
    if (!IsWindow(parent)) return g_api->error(L, "gui.createStatusBar: invalid parent");
    std::wstring text = g_api->gettop(L) >= 2 ? stringAt(L, 2) : L"";
    ensureWindowClasses();
    HWND child = CreateWindowExW(0, STATUSCLASSNAMEW, text.c_str(), WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
    if (!child) { g_api->pushnil(L); return 1; }
    pushHandle(L, child); return 1;
}
static int createToolbar(lua_State* L) {
    HWND parent = getHandle(L, 1);
    if (!IsWindow(parent) || !ensureWindowClasses()) { g_api->pushnil(L); return 1; }
    HWND toolbar = CreateWindowExW(0, TOOLBARCLASSNAMEW, L"", WS_CHILD | WS_VISIBLE | TBSTYLE_FLAT |
        TBSTYLE_TOOLTIPS | CCS_TOP | CCS_NODIVIDER, 0, 0, 0, 0, parent, nullptr, g_instance, nullptr);
    if (!toolbar) { g_api->pushnil(L); return 1; }
    SendMessageW(toolbar, TB_BUTTONSTRUCTSIZE, sizeof(TBBUTTON), 0);
    SetWindowSubclass(toolbar, childSubclassProc, 1, 0);
    pushHandle(L, toolbar); return 1;
}
static int toolbarAddButton(lua_State* L) {
    HWND toolbar = getHandle(L, 1);
    int command = intAt(L, 2);
    std::wstring text = stringAt(L, 3);
    if (!IsWindow(toolbar) || !classIs(toolbar, TOOLBARCLASSNAMEW) || command < 1 || command > 65535) {
        g_api->pushboolean(L, 0); return 1;
    }
    LRESULT stringIndex = SendMessageW(toolbar, TB_ADDSTRINGW, 0, reinterpret_cast<LPARAM>(text.c_str()));
    if (stringIndex < 0) { g_api->pushboolean(L, 0); return 1; }
    TBBUTTON button{};
    button.iBitmap = I_IMAGENONE;
    button.idCommand = command;
    button.fsState = TBSTATE_ENABLED;
    button.fsStyle = BTNS_BUTTON | BTNS_AUTOSIZE | BTNS_SHOWTEXT;
    button.iString = static_cast<INT_PTR>(stringIndex);
    BOOL ok = SendMessageW(toolbar, TB_ADDBUTTONS, 1, reinterpret_cast<LPARAM>(&button)) != FALSE;
    SendMessageW(toolbar, TB_AUTOSIZE, 0, 0);
    g_api->pushboolean(L, ok); return 1;
}
static int toolbarAddSeparator(lua_State* L) {
    HWND toolbar = getHandle(L, 1);
    if (!IsWindow(toolbar) || !classIs(toolbar, TOOLBARCLASSNAMEW)) { g_api->pushboolean(L, 0); return 1; }
    TBBUTTON button{}; button.iBitmap = 0; button.idCommand = 0; button.fsState = TBSTATE_ENABLED; button.fsStyle = BTNS_SEP;
    BOOL ok = SendMessageW(toolbar, TB_ADDBUTTONS, 1, reinterpret_cast<LPARAM>(&button)) != FALSE;
    SendMessageW(toolbar, TB_AUTOSIZE, 0, 0); g_api->pushboolean(L, ok); return 1;
}
static int createToolTip(lua_State* L) {
    HWND parent = getHandle(L, 1);
    if (!IsWindow(parent) || !ensureWindowClasses()) { g_api->pushnil(L); return 1; }
    HWND tooltip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, parent, nullptr, g_instance, nullptr);
    if (!tooltip) { g_api->pushnil(L); return 1; }
    SendMessageW(tooltip, TTM_SETMAXTIPWIDTH, 0, 500);
    pushHandle(L, tooltip); return 1;
}
static int setToolTip(lua_State* L) {
    HWND tooltip = getHandle(L, 1), control = getHandle(L, 2);
    std::wstring text = stringAt(L, 3);
    if (!IsWindow(tooltip) || !IsWindow(control)) { g_api->pushboolean(L, 0); return 1; }
    g_ctx.tooltipStrings.push_back(std::move(text));
    TOOLINFOW info{}; info.cbSize = sizeof(info); info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    info.hwnd = GetParent(control); info.uId = reinterpret_cast<UINT_PTR>(control);
    info.lpszText = g_ctx.tooltipStrings.back().data();
    BOOL ok = SendMessageW(tooltip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info)) != FALSE;
    g_api->pushboolean(L, ok); return 1;
}
static int setStatusText(lua_State* L) {
    HWND status = getHandle(L, 1); std::wstring text = stringAt(L, 2);
    int part = g_api->gettop(L) >= 3 ? intAt(L, 3) : 0;
    g_api->pushboolean(L, IsWindow(status) && classIs(status, STATUSCLASSNAMEW) &&
        SendMessageW(status, SB_SETTEXTW, static_cast<WPARAM>(part), reinterpret_cast<LPARAM>(text.c_str())));
    return 1;
}
static int setDate(lua_State* L) {
    HWND h = getHandle(L, 1); SYSTEMTIME st{};
    st.wYear = wordAt(L, 2); st.wMonth = wordAt(L, 3); st.wDay = wordAt(L, 4);
    st.wHour = g_api->gettop(L) >= 5 ? wordAt(L, 5) : 0;
    st.wMinute = g_api->gettop(L) >= 6 ? wordAt(L, 6) : 0;
    st.wSecond = g_api->gettop(L) >= 7 ? wordAt(L, 7) : 0;
    FILETIME validation{};
    if (st.wYear < 1601 || st.wMonth < 1 || st.wMonth > 12 || st.wDay < 1 || st.wDay > 31 ||
        st.wHour > 23 || st.wMinute > 59 || st.wSecond > 59 || !SystemTimeToFileTime(&st, &validation))
        return g_api->error(L, "gui.setDate: invalid date/time");
    bool ok = false;
    if (IsWindow(h) && classIs(h, DATETIMEPICK_CLASSW)) ok = DateTime_SetSystemtime(h, GDT_VALID, &st) != FALSE;
    else if (IsWindow(h) && classIs(h, MONTHCAL_CLASSW)) ok = MonthCal_SetCurSel(h, &st) != FALSE;
    g_api->pushboolean(L, ok);
    return 1;
}
static int getDate(lua_State* L) {
    HWND h = getHandle(L, 1); SYSTEMTIME st{};
    bool ok = false;
    if (IsWindow(h) && classIs(h, DATETIMEPICK_CLASSW)) ok = DateTime_GetSystemtime(h, &st) == GDT_VALID;
    else if (IsWindow(h) && classIs(h, MONTHCAL_CLASSW)) ok = MonthCal_GetCurSel(h, &st) != FALSE;
    if (!ok) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, st.wYear); g_api->pushinteger(L, st.wMonth); g_api->pushinteger(L, st.wDay);
    g_api->pushinteger(L, st.wHour); g_api->pushinteger(L, st.wMinute); g_api->pushinteger(L, st.wSecond);
    return 6;
}
static int setHotKey(lua_State* L) {
    HWND h = getHandle(L, 1); WORD key = wordAt(L, 2); WORD modifiers = wordAt(L, 3);
    g_api->pushboolean(L, IsWindow(h) && classIs(h, HOTKEY_CLASSW) && SendMessageW(h, HKM_SETHOTKEY, MAKEWORD(key, modifiers), 0) == 0);
    return 1;
}
static int getHotKey(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h) || !classIs(h, HOTKEY_CLASSW)) { g_api->pushnil(L); return 1; }
    WORD value = static_cast<WORD>(SendMessageW(h, HKM_GETHOTKEY, 0, 0));
    g_api->pushinteger(L, LOBYTE(value)); g_api->pushinteger(L, HIBYTE(value)); return 2;
}

static int createRichEdit(lua_State* L) {
    if (!g_ctx.richEditModule) g_ctx.richEditModule = LoadLibraryW(L"Msftedit.dll");
    if (!g_ctx.richEditModule) { g_api->pushnil(L); return 1; }
    return createControlImpl(L, MSFTEDIT_CLASS, WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL |
        ES_WANTRETURN | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, "gui.createRichEdit");
}

static int showWindow(lua_State* L) {
    HWND hwnd = getHandle(L, 1);
    int command = SW_SHOW;
    double value = 0;
    if (g_api->gettop(L) >= 2 && optionalNumber(L, 2, value)) command = static_cast<int>(value);
    if (!IsWindow(hwnd)) { g_api->pushboolean(L, 0); return 1; }
    ShowWindow(hwnd, command); UpdateWindow(hwnd); g_api->pushboolean(L, 1); return 1;
}
static int hideWindow(lua_State* L) { HWND h = getHandle(L, 1); if (IsWindow(h)) { ShowWindow(h, SW_HIDE); g_api->pushboolean(L, 1); } else g_api->pushboolean(L, 0); return 1; }
static int destroyWindow(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && DestroyWindow(h)); return 1; }
static int closeWindow(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && PostMessageW(h, WM_CLOSE, 0, 0)); return 1; }
static int setText(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring text = stringAt(L, 2);
    g_api->pushboolean(L, IsWindow(h) && SetWindowTextW(h, text.c_str())); return 1;
}
static int getText(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    int length = GetWindowTextLengthW(h);
    std::vector<wchar_t> buffer(static_cast<std::size_t>(length) + 1, L'\0');
    GetWindowTextW(h, buffer.data(), length + 1);
    std::string value = wideToUtf8(buffer.data());
    g_api->pushlstring(L, value.data(), value.size()); return 1;
}
static int setTitle(lua_State* L) { return setText(L); }
static int getTitle(lua_State* L) { return getText(L); }
static int setVisible(lua_State* L) {
    HWND h = getHandle(L, 1); int visible = g_api->gettop(L) >= 2 && g_api->toboolean(L, 2);
    if (IsWindow(h)) { ShowWindow(h, visible ? SW_SHOW : SW_HIDE); g_api->pushboolean(L, 1); }
    else g_api->pushboolean(L, 0);
    return 1;
}
static int isVisible(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && IsWindowVisible(h)); return 1; }
static int setEnabled(lua_State* L) {
    HWND h = getHandle(L, 1); int enabled = g_api->gettop(L) >= 2 && g_api->toboolean(L, 2);
    if (IsWindow(h)) { EnableWindow(h, enabled); g_api->pushboolean(L, 1); }
    else g_api->pushboolean(L, 0);
    return 1;
}
static int isEnabled(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && IsWindowEnabled(h)); return 1; }
static int setFocus(lua_State* L) { HWND h = getHandle(L, 1); if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; } SetFocus(h); g_api->pushboolean(L, GetFocus() == h); return 1; }
static int bringToFront(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && SetForegroundWindow(h)); return 1; }
static int centerWindow(lua_State* L) {
    HWND h = getHandle(L, 1); RECT r{};
    if (!IsWindow(h) || !GetWindowRect(h, &r)) { g_api->pushboolean(L, 0); return 1; }
    int w = r.right - r.left, hgt = r.bottom - r.top;
    MONITORINFO monitor{}; monitor.cbSize = sizeof(monitor);
    HMONITOR nearest = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
    if (!nearest || !GetMonitorInfoW(nearest, &monitor)) { g_api->pushboolean(L, 0); return 1; }
    const RECT area = monitor.rcWork;
    int x = area.left + ((area.right - area.left) - w) / 2;
    int y = area.top + ((area.bottom - area.top) - hgt) / 2;
    g_api->pushboolean(L, SetWindowPos(h, nullptr, x, y, 0, 0, SWP_NOZORDER | SWP_NOSIZE)); return 1;
}
static int setPosition(lua_State* L) {
    HWND h = getHandle(L, 1); int x = intAt(L, 2), y = intAt(L, 3);
    g_api->pushboolean(L, IsWindow(h) && SetWindowPos(h, nullptr, x, y, 0, 0, SWP_NOZORDER | SWP_NOSIZE)); return 1;
}
static int setSize(lua_State* L) {
    HWND h = getHandle(L, 1); int w = intAt(L, 2), hgt = intAt(L, 3);
    g_api->pushboolean(L, IsWindow(h) && w > 0 && hgt > 0 && SetWindowPos(h, nullptr, 0, 0, w, hgt, SWP_NOZORDER | SWP_NOMOVE)); return 1;
}
static int setRect(lua_State* L) {
    HWND h = getHandle(L, 1);
    int x = intAt(L, 2), y = intAt(L, 3);
    int w = intAt(L, 4), ht = intAt(L, 5);
    g_api->pushboolean(L, IsWindow(h) && w > 0 && ht > 0 && SetWindowPos(h, nullptr, x, y, w, ht, SWP_NOZORDER)); return 1;
}
static int getRect(lua_State* L) {
    HWND h = getHandle(L, 1); RECT r{};
    if (!IsWindow(h) || !GetWindowRect(h, &r)) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, r.left); g_api->pushinteger(L, r.top);
    g_api->pushinteger(L, r.right - r.left); g_api->pushinteger(L, r.bottom - r.top); return 4;
}
static int getClientRect(lua_State* L) {
    HWND h = getHandle(L, 1);
    RECT r{};
    if (!IsWindow(h) || !GetClientRect(h, &r)) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, r.left);
    g_api->pushinteger(L, r.top);
    g_api->pushinteger(L, r.right - r.left);
    g_api->pushinteger(L, r.bottom - r.top);
    return 4;
}
static int getClientSize(lua_State* L) {
    HWND h = getHandle(L, 1); RECT r{};
    if (!IsWindow(h) || !GetClientRect(h, &r)) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, r.right - r.left); g_api->pushinteger(L, r.bottom - r.top); return 2;
}
static int isWindow(lua_State* L) {
    g_api->pushboolean(L, IsWindow(getHandle(L, 1)) != FALSE);
    return 1;
}
static int getClassName(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    std::vector<wchar_t> buffer(512, L'\0');
    int length = GetClassNameW(h, buffer.data(), static_cast<int>(buffer.size()));
    if (length <= 0) { g_api->pushnil(L); return 1; }
    std::string value = wideToUtf8(buffer.data(), length);
    g_api->pushlstring(L, value.data(), value.size());
    return 1;
}
static int getWindowThreadId(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    DWORD processId = 0;
    DWORD threadId = GetWindowThreadProcessId(h, &processId);
    g_api->pushinteger(L, static_cast<lua_Integer>(threadId));
    g_api->pushinteger(L, static_cast<lua_Integer>(processId));
    return 2;
}
static int setMinimumSize(lua_State* L) {
    HWND h = getHandle(L, 1);
    int width = intAt(L, 2), height = intAt(L, 3);
    if (!IsWindow(h) || width < 1 || height < 1 || width > 32767 || height > 32767)
        return g_api->pushboolean(L, 0), 1;
    auto& limits = g_ctx.sizeConstraints[keyOf(h)];
    if (limits.hasMaximum && (width > limits.maximum.cx || height > limits.maximum.cy)) {
        g_api->pushboolean(L, 0); return 1;
    }
    limits.minimum = {width, height};
    limits.hasMinimum = true;
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    g_api->pushboolean(L, 1);
    return 1;
}
static int setMaximumSize(lua_State* L) {
    HWND h = getHandle(L, 1);
    int width = intAt(L, 2), height = intAt(L, 3);
    if (!IsWindow(h) || width < 1 || height < 1 || width > 32767 || height > 32767)
        return g_api->pushboolean(L, 0), 1;
    auto& limits = g_ctx.sizeConstraints[keyOf(h)];
    if (limits.hasMinimum && (width < limits.minimum.cx || height < limits.minimum.cy)) {
        g_api->pushboolean(L, 0); return 1;
    }
    limits.maximum = {width, height};
    limits.hasMaximum = true;
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    g_api->pushboolean(L, 1);
    return 1;
}
static int clearSizeConstraints(lua_State* L) {
    HWND h = getHandle(L, 1);
    bool removed = IsWindow(h) && g_ctx.sizeConstraints.erase(keyOf(h)) != 0;
    if (removed) SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    g_api->pushboolean(L, removed);
    return 1;
}

static int getParent(lua_State* L) {
    HWND h = getHandle(L, 1);
    HWND parent = IsWindow(h) ? GetParent(h) : nullptr;
    if (parent) pushHandle(L, parent); else g_api->pushnil(L);
    return 1;
}
static int setParent(lua_State* L) {
    HWND child = getHandle(L, 1), parent = getHandle(L, 2);
    if (!IsWindow(child) || (parent && !IsWindow(parent)) || child == parent) { g_api->pushnil(L); return 1; }
    SetLastError(ERROR_SUCCESS);
    const LONG_PTR oldStyle = GetWindowLongPtrW(child, GWL_STYLE);
    if (oldStyle == 0 && GetLastError() != ERROR_SUCCESS) { g_api->pushnil(L); return 1; }
    LONG_PTR newStyle = oldStyle;
    if (parent) newStyle = (newStyle | WS_CHILD) & ~static_cast<LONG_PTR>(WS_POPUP);
    else newStyle = (newStyle | WS_POPUP) & ~static_cast<LONG_PTR>(WS_CHILD);
    SetLastError(ERROR_SUCCESS);
    const LONG_PTR styleResult = SetWindowLongPtrW(child, GWL_STYLE, newStyle);
    if (styleResult == 0 && GetLastError() != ERROR_SUCCESS) { g_api->pushnil(L); return 1; }
    SetLastError(ERROR_SUCCESS);
    HWND old = SetParent(child, parent);
    const DWORD error = GetLastError();
    if (!old && error != ERROR_SUCCESS) {
        SetWindowLongPtrW(child, GWL_STYLE, oldStyle);
        SetWindowPos(child, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        g_api->pushnil(L);
        return 1;
    }
    if (!SetWindowPos(child, nullptr, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED)) {
        // Parenting succeeded; return the previous parent even if a non-fatal
        // frame refresh failed so the caller does not lose the new relationship.
    }
    if (old) pushHandle(L, old); else g_api->pushnil(L);
    return 1;
}
static int getStyle(lua_State* L) {
    HWND h = getHandle(L, 1); bool extended = g_api->gettop(L) >= 2 && g_api->toboolean(L, 2);
    if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, static_cast<lua_Integer>(GetWindowLongPtrW(h, extended ? GWL_EXSTYLE : GWL_STYLE)));
    return 1;
}
static int setStyle(lua_State* L) {
    HWND h = getHandle(L, 1); LONG_PTR style = static_cast<LONG_PTR>(static_cast<std::int32_t>(uint32At(L, 2)));
    bool extended = g_api->gettop(L) >= 3 && g_api->toboolean(L, 3);
    if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; }
    SetLastError(ERROR_SUCCESS);
    LONG_PTR previous = SetWindowLongPtrW(h, extended ? GWL_EXSTYLE : GWL_STYLE, style);
    if (previous == 0 && GetLastError() != ERROR_SUCCESS) { g_api->pushboolean(L, 0); return 1; }
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    g_api->pushboolean(L, 1); return 1;
}
static int invalidate(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && InvalidateRect(h, nullptr, TRUE)); return 1; }
static int update(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && UpdateWindow(h)); return 1; }

static int setCheck(lua_State* L) {
    HWND h = getHandle(L, 1); bool checked = g_api->gettop(L) >= 2 && g_api->toboolean(L, 2);
    if (!IsWindow(h) || !classIs(h, L"BUTTON")) { g_api->pushboolean(L, 0); return 1; }
    SendMessageW(h, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0); g_api->pushboolean(L, 1); return 1;
}
static int getCheck(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && classIs(h, L"BUTTON") && SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED); return 1; }
static int addItem(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring text = stringAt(L, 2);
    if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    LRESULT result = CB_ERR;
    if (classIs(h, WC_COMBOBOXW)) result = SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    else if (classIs(h, L"LISTBOX")) result = SendMessageW(h, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
    else if (classIs(h, WC_TABCONTROLW)) {
        TCITEMW item{}; item.mask = TCIF_TEXT; item.pszText = text.data();
        result = TabCtrl_InsertItem(h, TabCtrl_GetItemCount(h), &item);
    }
    if (result < 0) g_api->pushnil(L); else g_api->pushinteger(L, result + 1);
    return 1;
}
static int clearItems(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; }
    LRESULT result = CB_ERR;
    if (classIs(h, WC_COMBOBOXW)) result = SendMessageW(h, CB_RESETCONTENT, 0, 0);
    else if (classIs(h, L"LISTBOX")) result = SendMessageW(h, LB_RESETCONTENT, 0, 0);
    else if (classIs(h, WC_TABCONTROLW)) { TabCtrl_DeleteAllItems(h); result = 0; }
    else if (classIs(h, WC_LISTVIEWW)) { ListView_DeleteAllItems(h); result = 0; }
    if (result == CB_ERR || result == LB_ERR) g_api->pushboolean(L, 0);
    else g_api->pushboolean(L, 1);
    return 1;
}
static int setSelection(lua_State* L) {
    HWND h = getHandle(L, 1); int oneBased = intAt(L, 2);
    if (!IsWindow(h) || oneBased < 0) { g_api->pushboolean(L, 0); return 1; }
    int index = oneBased - 1;
    if (classIs(h, WC_COMBOBOXW)) {
        LRESULT result = SendMessageW(h, CB_SETCURSEL, static_cast<WPARAM>(index), 0);
        g_api->pushboolean(L, index == -1 || result != CB_ERR); return 1;
    }
    if (classIs(h, L"LISTBOX")) {
        LRESULT result = SendMessageW(h, LB_SETCURSEL, static_cast<WPARAM>(index), 0);
        g_api->pushboolean(L, index == -1 || result != LB_ERR); return 1;
    }
    if (classIs(h, WC_TABCONTROLW)) {
        int count = TabCtrl_GetItemCount(h);
        if (index >= count) { g_api->pushboolean(L, 0); return 1; }
        TabCtrl_SetCurSel(h, index); g_api->pushboolean(L, 1); return 1;
    }
    g_api->pushboolean(L, 0); return 1;
}
static int getSelection(lua_State* L) {
    HWND h = getHandle(L, 1); if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    LRESULT result = CB_ERR;
    if (classIs(h, WC_COMBOBOXW)) result = SendMessageW(h, CB_GETCURSEL, 0, 0);
    else if (classIs(h, L"LISTBOX")) result = SendMessageW(h, LB_GETCURSEL, 0, 0);
    else if (classIs(h, WC_TABCONTROLW)) result = TabCtrl_GetCurSel(h);
    if (result == CB_ERR || result == LB_ERR || result < 0) g_api->pushnil(L);
    else g_api->pushinteger(L, result + 1);
    return 1;
}
static int setRange(lua_State* L) {
    HWND h = getHandle(L, 1); int minimum = intAt(L, 2), maximum = intAt(L, 3);
    if (!IsWindow(h) || minimum > maximum) { g_api->pushboolean(L, 0); return 1; }
    if (classIs(h, PROGRESS_CLASSW)) SendMessageW(h, PBM_SETRANGE32, minimum, maximum);
    else if (classIs(h, TRACKBAR_CLASSW)) { SendMessageW(h, TBM_SETRANGEMIN, FALSE, minimum); SendMessageW(h, TBM_SETRANGEMAX, TRUE, maximum); }
    else if (classIs(h, L"SCROLLBAR")) SetScrollRange(h, SB_CTL, minimum, maximum, TRUE);
    else if (classIs(h, UPDOWN_CLASSW))
        SendMessageW(h, UDM_SETRANGE32, static_cast<WPARAM>(minimum), static_cast<LPARAM>(maximum));
    else { g_api->pushboolean(L, 0); return 1; }
    g_api->pushboolean(L, 1); return 1;
}
static int getRange(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    int minimum = 0, maximum = 0;
    if (classIs(h, PROGRESS_CLASSW)) {
        PBRANGE range{};
        SendMessageW(h, PBM_GETRANGE, TRUE, reinterpret_cast<LPARAM>(&range));
        minimum = range.iLow;
        maximum = range.iHigh;
    } else if (classIs(h, TRACKBAR_CLASSW)) {
        minimum = static_cast<int>(SendMessageW(h, TBM_GETRANGEMIN, 0, 0));
        maximum = static_cast<int>(SendMessageW(h, TBM_GETRANGEMAX, 0, 0));
    } else if (classIs(h, L"SCROLLBAR")) {
        if (!GetScrollRange(h, SB_CTL, &minimum, &maximum)) { g_api->pushnil(L); return 1; }
    } else if (classIs(h, UPDOWN_CLASSW)) {
        SendMessageW(h, UDM_GETRANGE32, reinterpret_cast<WPARAM>(&minimum),
                     reinterpret_cast<LPARAM>(&maximum));
    } else {
        g_api->pushnil(L);
        return 1;
    }
    g_api->pushinteger(L, minimum);
    g_api->pushinteger(L, maximum);
    return 2;
}

static int setValue(lua_State* L) {
    HWND h = getHandle(L, 1); int value = intAt(L, 2);
    if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; }
    if (classIs(h, PROGRESS_CLASSW)) SendMessageW(h, PBM_SETPOS, value, 0);
    else if (classIs(h, TRACKBAR_CLASSW)) SendMessageW(h, TBM_SETPOS, TRUE, value);
    else if (classIs(h, L"SCROLLBAR")) SetScrollPos(h, SB_CTL, value, TRUE);
    else if (classIs(h, UPDOWN_CLASSW)) SendMessageW(h, UDM_SETPOS32, 0, value);
    else { g_api->pushboolean(L, 0); return 1; }
    g_api->pushboolean(L, 1); return 1;
}
static int getValue(lua_State* L) {
    HWND h = getHandle(L, 1); if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    if (classIs(h, TRACKBAR_CLASSW)) g_api->pushinteger(L, SendMessageW(h, TBM_GETPOS, 0, 0));
    else if (classIs(h, PROGRESS_CLASSW)) g_api->pushinteger(L, SendMessageW(h, PBM_GETPOS, 0, 0));
    else if (classIs(h, L"SCROLLBAR")) g_api->pushinteger(L, GetScrollPos(h, SB_CTL));
    else if (classIs(h, UPDOWN_CLASSW)) {
        BOOL error = FALSE;
        int value = static_cast<int>(SendMessageW(h, UDM_GETPOS32, 0, reinterpret_cast<LPARAM>(&error)));
        if (error) g_api->pushnil(L); else g_api->pushinteger(L, value);
    } else g_api->pushnil(L);
    return 1;
}
static int listViewAddColumn(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring text = stringAt(L, 2); int width = intAt(L, 3);
    if (!IsWindow(h) || !classIs(h, WC_LISTVIEWW) || width <= 0) { g_api->pushnil(L); return 1; }
    int index = Header_GetItemCount(ListView_GetHeader(h));
    LVCOLUMNW column{}; column.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    column.pszText = text.data(); column.cx = width; column.iSubItem = index;
    int result = ListView_InsertColumn(h, index, &column);
    if (result < 0) g_api->pushnil(L); else g_api->pushinteger(L, result + 1);
    return 1;
}
static int listViewAddItem(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring text = stringAt(L, 2);
    if (!IsWindow(h) || !classIs(h, WC_LISTVIEWW)) { g_api->pushnil(L); return 1; }
    int index = ListView_GetItemCount(h);
    LVITEMW item{}; item.mask = LVIF_TEXT; item.iItem = index; item.iSubItem = 0; item.pszText = text.data();
    int result = ListView_InsertItem(h, &item);
    if (result < 0) g_api->pushnil(L); else g_api->pushinteger(L, result + 1);
    return 1;
}
static int listViewSetSubItem(lua_State* L) {
    HWND h = getHandle(L, 1); int row = indexAt(L, 2); int col = indexAt(L, 3);
    std::wstring text = stringAt(L, 4);
    LVITEMW item{}; item.iItem = row; item.iSubItem = col; item.mask = LVIF_TEXT; item.pszText = text.data();
    g_api->pushboolean(L, IsWindow(h) && row >= 0 && col >= 0 && ListView_SetItem(h, &item)); return 1;
}
static int listViewClear(lua_State* L) { HWND h = getHandle(L, 1); g_api->pushboolean(L, IsWindow(h) && classIs(h, WC_LISTVIEWW) && ListView_DeleteAllItems(h)); return 1; }
static int listViewGetSelected(lua_State* L) {
    HWND h = getHandle(L, 1); if (!IsWindow(h) || !classIs(h, WC_LISTVIEWW)) { g_api->pushnil(L); return 1; }
    int index = ListView_GetNextItem(h, -1, LVNI_SELECTED);
    if (index < 0) g_api->pushnil(L); else g_api->pushinteger(L, index + 1);
    return 1;
}
static int listViewGetText(lua_State* L) {
    HWND h = getHandle(L, 1);
    int row = indexAt(L, 2);
    int column = indexAt(L, 3);
    if (!IsWindow(h) || !classIs(h, WC_LISTVIEWW) || row < 0 || column < 0 ||
        row >= ListView_GetItemCount(h)) { g_api->pushnil(L); return 1; }
    std::vector<wchar_t> buffer(32768, L'\0');
    ListView_GetItemText(h, row, column, buffer.data(), static_cast<int>(buffer.size()));
    std::string text = wideToUtf8(buffer.data());
    g_api->pushlstring(L, text.data(), text.size());
    return 1;
}
static int listViewSetSelected(lua_State* L) {
    HWND h = getHandle(L, 1);
    int row = indexAt(L, 2);
    bool selected = g_api->gettop(L) >= 3 && g_api->toboolean(L, 3);
    if (!IsWindow(h) || !classIs(h, WC_LISTVIEWW) || row < 0 || row >= ListView_GetItemCount(h)) {
        g_api->pushboolean(L, 0); return 1;
    }
    ListView_SetItemState(h, row, selected ? LVIS_SELECTED | LVIS_FOCUSED : 0, LVIS_SELECTED | LVIS_FOCUSED);
    g_api->pushboolean(L, 1); return 1;
}
static int listViewDeleteItem(lua_State* L) {
    HWND h = getHandle(L, 1); int row = indexAt(L, 2);
    g_api->pushboolean(L, IsWindow(h) && classIs(h, WC_LISTVIEWW) && row >= 0 && ListView_DeleteItem(h, row));
    return 1;
}
static int tabAddItem(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring text = stringAt(L, 2);
    if (!IsWindow(h) || !classIs(h, WC_TABCONTROLW)) { g_api->pushnil(L); return 1; }
    TCITEMW item{}; item.mask = TCIF_TEXT; item.pszText = text.data();
    int index = TabCtrl_InsertItem(h, TabCtrl_GetItemCount(h), &item);
    if (index < 0) g_api->pushnil(L); else g_api->pushinteger(L, index + 1);
    return 1;
}
static int treeAddItem(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring text = stringAt(L, 2);
    if (!IsWindow(h) || !classIs(h, WC_TREEVIEWW)) { g_api->pushnil(L); return 1; }
    HTREEITEM parent = TVI_ROOT;
    if (g_api->gettop(L) >= 3 && g_api->type(L, 3) == 2) parent = reinterpret_cast<HTREEITEM>(g_api->touserdata(L, 3));
    TVINSERTSTRUCTW insert{}; insert.hParent = parent; insert.hInsertAfter = TVI_LAST;
    insert.item.mask = TVIF_TEXT; insert.item.pszText = text.data();
    HTREEITEM result = TreeView_InsertItem(h, &insert);
    if (!result) g_api->pushnil(L); else g_api->pushlightuserdata(L, result);
    return 1;
}
static HTREEITEM treeItemAt(lua_State* L, int index) {
    return reinterpret_cast<HTREEITEM>(g_api->touserdata(L, index));
}
static int treeGetSelected(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h) || !classIs(h, WC_TREEVIEWW)) { g_api->pushnil(L); return 1; }
    HTREEITEM item = TreeView_GetSelection(h);
    if (item) g_api->pushlightuserdata(L, item); else g_api->pushnil(L);
    return 1;
}
static int treeGetParent(lua_State* L) {
    HWND h = getHandle(L, 1); HTREEITEM item = treeItemAt(L, 2);
    if (!IsWindow(h) || !classIs(h, WC_TREEVIEWW) || !item) { g_api->pushnil(L); return 1; }
    HTREEITEM parent = TreeView_GetParent(h, item);
    if (parent) g_api->pushlightuserdata(L, parent); else g_api->pushnil(L);
    return 1;
}
static int treeGetText(lua_State* L) {
    HWND h = getHandle(L, 1); HTREEITEM item = treeItemAt(L, 2);
    if (!IsWindow(h) || !classIs(h, WC_TREEVIEWW) || !item) { g_api->pushnil(L); return 1; }
    std::vector<wchar_t> buffer(32768, L'\0');
    TVITEMW value{}; value.mask = TVIF_TEXT; value.hItem = item;
    value.pszText = buffer.data(); value.cchTextMax = static_cast<int>(buffer.size());
    if (!TreeView_GetItem(h, &value)) { g_api->pushnil(L); return 1; }
    std::string text = wideToUtf8(buffer.data());
    g_api->pushlstring(L, text.data(), text.size());
    return 1;
}
static int treeSetText(lua_State* L) {
    HWND h = getHandle(L, 1); HTREEITEM item = treeItemAt(L, 2); std::wstring text = stringAt(L, 3);
    if (!IsWindow(h) || !classIs(h, WC_TREEVIEWW) || !item) { g_api->pushboolean(L, 0); return 1; }
    TVITEMW value{}; value.mask = TVIF_TEXT; value.hItem = item; value.pszText = text.data();
    g_api->pushboolean(L, TreeView_SetItem(h, &value));
    return 1;
}
static int treeDeleteItem(lua_State* L) {
    HWND h = getHandle(L, 1); HTREEITEM item = treeItemAt(L, 2);
    g_api->pushboolean(L, IsWindow(h) && classIs(h, WC_TREEVIEWW) && item && TreeView_DeleteItem(h, item));
    return 1;
}
static int treeExpand(lua_State* L) {
    HWND h = getHandle(L, 1); HTREEITEM item = treeItemAt(L, 2);
    bool expand = g_api->gettop(L) >= 3 && g_api->toboolean(L, 3);
    if (!IsWindow(h) || !classIs(h, WC_TREEVIEWW) || !item) { g_api->pushboolean(L, 0); return 1; }
    g_api->pushboolean(L, TreeView_Expand(h, item, expand ? TVE_EXPAND : TVE_COLLAPSE));
    return 1;
}
static int treeSelect(lua_State* L) {
    HWND h = getHandle(L, 1); HTREEITEM item = treeItemAt(L, 2);
    g_api->pushboolean(L, IsWindow(h) && classIs(h, WC_TREEVIEWW) && item && TreeView_SelectItem(h, item));
    return 1;
}
static int setBuddy(lua_State* L) {
    HWND spin = getHandle(L, 1), buddy = getHandle(L, 2);
    if (!IsWindow(spin) || !IsWindow(buddy) || !classIs(spin, UPDOWN_CLASSW)) { g_api->pushnil(L); return 1; }
    HWND previous = reinterpret_cast<HWND>(SendMessageW(spin, UDM_SETBUDDY, reinterpret_cast<WPARAM>(buddy), 0));
    if (previous) pushHandle(L, previous); else g_api->pushnil(L); return 1;
}

static int registerEvent(lua_State* L) {
    HWND target = getHandle(L, 1);
    std::wstring eventW = stringAt(L, 2);
    std::string event = wideToUtf8(eventW.c_str());
    if (!setEvent(target, event, L, 3)) return g_api->error(L, "gui.on: invalid handle or callback function");
    g_api->pushboolean(L, 1); return 1;
}
static int onClick(lua_State* L) { if (!setEvent(getHandle(L, 1), "click", L, 2)) return g_api->error(L, "gui.onClick: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onChange(lua_State* L) { if (!setEvent(getHandle(L, 1), "change", L, 2)) return g_api->error(L, "gui.onChange: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onClose(lua_State* L) { if (!setEvent(getHandle(L, 1), "close", L, 2)) return g_api->error(L, "gui.onClose: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onInput(lua_State* L) { if (!setEvent(getHandle(L, 1), "input", L, 2)) return g_api->error(L, "gui.onInput: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onDestroy(lua_State* L) { if (!setEvent(getHandle(L, 1), "destroy", L, 2)) return g_api->error(L, "gui.onDestroy: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onMenu(lua_State* L) { if (!setEvent(getHandle(L, 1), "menu", L, 2)) return g_api->error(L, "gui.onMenu: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onResize(lua_State* L) { if (!setEvent(getHandle(L, 1), "resize", L, 2)) return g_api->error(L, "gui.onResize: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onKeyDown(lua_State* L) { if (!setEvent(getHandle(L, 1), "keyDown", L, 2)) return g_api->error(L, "gui.onKeyDown: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onKeyUp(lua_State* L) { if (!setEvent(getHandle(L, 1), "keyUp", L, 2)) return g_api->error(L, "gui.onKeyUp: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onSysKeyDown(lua_State* L) { if (!setEvent(getHandle(L, 1), "sysKeyDown", L, 2)) return g_api->error(L, "gui.onSysKeyDown: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onSysKeyUp(lua_State* L) { if (!setEvent(getHandle(L, 1), "sysKeyUp", L, 2)) return g_api->error(L, "gui.onSysKeyUp: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onDpiChanged(lua_State* L) { if (!setEvent(getHandle(L, 1), "dpiChanged", L, 2)) return g_api->error(L, "gui.onDpiChanged: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onSelect(lua_State* L) { if (!setEvent(getHandle(L, 1), "select", L, 2)) return g_api->error(L, "gui.onSelect: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onTimer(lua_State* L) { if (!setEvent(getHandle(L, 1), "timer", L, 2)) return g_api->error(L, "gui.onTimer: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onPaint(lua_State* L) { if (!setEvent(getHandle(L, 1), "paint", L, 2)) return g_api->error(L, "gui.onPaint: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onMouseDown(lua_State* L) { if (!setEvent(getHandle(L, 1), "mouseDown", L, 2)) return g_api->error(L, "gui.onMouseDown: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onMouseUp(lua_State* L) { if (!setEvent(getHandle(L, 1), "mouseUp", L, 2)) return g_api->error(L, "gui.onMouseUp: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onMouseMove(lua_State* L) { if (!setEvent(getHandle(L, 1), "mouseMove", L, 2)) return g_api->error(L, "gui.onMouseMove: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onMouseWheel(lua_State* L) { if (!setEvent(getHandle(L, 1), "mouseWheel", L, 2)) return g_api->error(L, "gui.onMouseWheel: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onMouseHWheel(lua_State* L) { if (!setEvent(getHandle(L, 1), "mouseHWheel", L, 2)) return g_api->error(L, "gui.onMouseHWheel: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onDoubleClick(lua_State* L) { if (!setEvent(getHandle(L, 1), "doubleClick", L, 2)) return g_api->error(L, "gui.onDoubleClick: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onChar(lua_State* L) { if (!setEvent(getHandle(L, 1), "char", L, 2)) return g_api->error(L, "gui.onChar: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onFocus(lua_State* L) { if (!setEvent(getHandle(L, 1), "focus", L, 2)) return g_api->error(L, "gui.onFocus: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onBlur(lua_State* L) { if (!setEvent(getHandle(L, 1), "blur", L, 2)) return g_api->error(L, "gui.onBlur: invalid handle or callback"); g_api->pushboolean(L, 1); return 1; }
static int onCommand(lua_State* L) {
    HWND target = getHandle(L, 1);
    int commandId = intAt(L, 2);
    if (commandId < 0 || commandId > 65535) return g_api->error(L, "gui.onCommand: command ID out of range");
    std::string event = "command:" + std::to_string(commandId);
    if (!setEvent(target, event, L, 3)) return g_api->error(L, "gui.onCommand: invalid window or callback");
    g_api->pushboolean(L, 1); return 1;
}
static int onNotify(lua_State* L) {
    HWND target = getHandle(L, 1);
    int code = intAt(L, 2);
    std::string event = "notify:" + std::to_string(code);
    if (!setEvent(target, event, L, 3)) return g_api->error(L, "gui.onNotify: invalid window or callback");
    g_api->pushboolean(L, 1);
    return 1;
}
static int unbind(lua_State* L) {
    HWND target = getHandle(L, 1); std::string event = wideToUtf8(stringAt(L, 2).c_str());
    auto it = g_ctx.callbacks.find({keyOf(target), event});
    if (it == g_ctx.callbacks.end()) { g_api->pushboolean(L, 0); return 1; }
    g_api->unref(L, REGISTRY_INDEX, it->second); g_ctx.callbacks.erase(it);
    g_api->pushboolean(L, 1); return 1;
}

static int enableFileDrop(lua_State* L) {
    HWND h = getHandle(L, 1);
    const bool enabled = g_api->gettop(L) >= 2 && g_api->toboolean(L, 2);
    if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; }
    DragAcceptFiles(h, enabled ? TRUE : FALSE);
    g_api->pushboolean(L, 1);
    return 1;
}
static int onDropFiles(lua_State* L) {
    if (!setEvent(getHandle(L, 1), "dropFiles", L, 2))
        return g_api->error(L, "gui.onDropFiles: invalid window or callback");
    g_api->pushboolean(L, 1);
    return 1;
}
static int registerHotKey(lua_State* L) {
    HWND h = getHandle(L, 1);
    int id = intAt(L, 2);
    UINT modifiers = uint32At(L, 3);
    UINT key = uint32At(L, 4);
    if (!IsWindow(h) || id < 1 || id > 0xBFFF || key < 1 || key > 255 ||
        (modifiers & ~(MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN | MOD_NOREPEAT)) != 0) {
        g_api->pushboolean(L, 0);
        return 1;
    }
    g_api->pushboolean(L, RegisterHotKey(h, id, modifiers, key) != FALSE);
    return 1;
}
static int unregisterHotKey(lua_State* L) {
    HWND h = getHandle(L, 1);
    int id = intAt(L, 2);
    g_api->pushboolean(L, IsWindow(h) && id >= 1 && id <= 0xBFFF && UnregisterHotKey(h, id));
    return 1;
}
static int onHotKey(lua_State* L) {
    if (!setEvent(getHandle(L, 1), "hotKey", L, 2))
        return g_api->error(L, "gui.onHotKey: invalid window or callback");
    g_api->pushboolean(L, 1);
    return 1;
}
static int onScroll(lua_State* L) {
    if (!setEvent(getHandle(L, 1), "scroll", L, 2))
        return g_api->error(L, "gui.onScroll: invalid window/control or callback");
    g_api->pushboolean(L, 1);
    return 1;
}

static int setTimer(lua_State* L) {
    HWND h = getHandle(L, 1); UINT_PTR id = g_api->gettop(L) >= 3 ? uint32At(L, 2) : 0;
    UINT interval = uint32At(L, g_api->gettop(L) >= 3 ? 3 : 2);
    if (!IsWindow(h) || interval < 1 || interval > 0x7FFFFFFF) { g_api->pushnil(L); return 1; }
    UINT_PTR timer = SetTimer(h, id, interval, nullptr);
    if (!timer) g_api->pushnil(L); else g_api->pushinteger(L, static_cast<lua_Integer>(timer));
    return 1;
}
static int killTimer(lua_State* L) {
    HWND h = getHandle(L, 1); UINT_PTR id = uint32At(L, 2);
    g_api->pushboolean(L, IsWindow(h) && KillTimer(h, id)); return 1;
}
static int messageLoop(lua_State* L) {
    MSG msg{}; BOOL result;
    while ((result = GetMessageW(&msg, nullptr, 0, 0)) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (result == -1) return g_api->error(L, "gui.messageLoop: GetMessageW failed (%lu)", GetLastError());
    g_api->pushinteger(L, static_cast<lua_Integer>(msg.wParam)); return 1;
}
static int pumpMessages(lua_State* L) {
    int limit = g_api->gettop(L) >= 1 ? intAt(L, 1) : 1000;
    if (limit < 1) limit = 1;
    if (limit > 100000) limit = 100000;
    MSG msg{}; int count = 0;
    while (count < limit && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) { g_api->pushboolean(L, 0); g_api->pushinteger(L, msg.wParam); return 2; }
        TranslateMessage(&msg); DispatchMessageW(&msg); ++count;
    }
    g_api->pushboolean(L, 1); g_api->pushinteger(L, count); return 2;
}
static int postQuit(lua_State* L) { int code = g_api->gettop(L) >= 1 ? intAt(L, 1) : 0; PostQuitMessage(code); return 0; }

static int createMenu(lua_State* L) {
    HMENU menu = CreateMenu(); if (!menu) { g_api->pushnil(L); return 1; }
    g_ctx.menus.insert(menu); g_api->pushlightuserdata(L, menu); return 1;
}
static int createPopupMenu(lua_State* L) {
    HMENU menu = CreatePopupMenu(); if (!menu) { g_api->pushnil(L); return 1; }
    g_ctx.menus.insert(menu); g_api->pushlightuserdata(L, menu); return 1;
}
static int appendMenu(lua_State* L) {
    HMENU menu = reinterpret_cast<HMENU>(g_api->touserdata(L, 1));
    UINT id = uint32At(L, 2); std::wstring text = stringAt(L, 3);
    g_api->pushboolean(L, menu && AppendMenuW(menu, MF_STRING, id, text.c_str())); return 1;
}
static int appendSubMenu(lua_State* L) {
    HMENU menu = reinterpret_cast<HMENU>(g_api->touserdata(L, 1));
    HMENU sub = reinterpret_cast<HMENU>(g_api->touserdata(L, 2)); std::wstring text = stringAt(L, 3);
    g_api->pushboolean(L, menu && sub && AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), text.c_str())); return 1;
}
static int appendSeparator(lua_State* L) { HMENU menu = reinterpret_cast<HMENU>(g_api->touserdata(L, 1)); g_api->pushboolean(L, menu && AppendMenuW(menu, MF_SEPARATOR, 0, nullptr)); return 1; }
static int setMenu(lua_State* L) {
    HWND h = getHandle(L, 1); HMENU menu = reinterpret_cast<HMENU>(g_api->touserdata(L, 2));
    g_api->pushboolean(L, IsWindow(h) && SetMenu(h, menu) && DrawMenuBar(h)); return 1;
}
static int checkMenuItem(lua_State* L) {
    HMENU menu = reinterpret_cast<HMENU>(g_api->touserdata(L, 1)); UINT id = uint32At(L, 2);
    bool checked = g_api->gettop(L) >= 3 && g_api->toboolean(L, 3);
    UINT result = menu ? CheckMenuItem(menu, id, MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED)) : static_cast<UINT>(-1);
    g_api->pushboolean(L, result != static_cast<UINT>(-1)); return 1;
}
static int enableMenuItem(lua_State* L) {
    HMENU menu = reinterpret_cast<HMENU>(g_api->touserdata(L, 1)); UINT id = uint32At(L, 2);
    bool enabled = g_api->gettop(L) >= 3 && g_api->toboolean(L, 3);
    g_api->pushboolean(L, menu && EnableMenuItem(menu, id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED)) != -1); return 1;
}

static std::wstring makeDialogFilter(const std::wstring& source) {
    if (source.empty()) { std::wstring fallback = L"All Files (*.*)"; fallback.push_back(L'\0'); fallback += L"*.*"; fallback.push_back(L'\0'); fallback.push_back(L'\0'); return fallback; }
    std::wstring result = source;
    for (wchar_t& c : result) if (c == L'|') c = L'\0';
    if (result.empty() || result.back() != L'\0') result.push_back(L'\0');
    result.push_back(L'\0');
    return result;
}
static int fileDialog(lua_State* L, bool save) {
    std::wstring filter = g_api->gettop(L) >= 1 ? stringAt(L, 1) : L"All Files (*.*)|*.*";
    std::wstring title = g_api->gettop(L) >= 2 ? stringAt(L, 2) : (save ? L"Save File" : L"Open File");
    std::wstring initialDirectory = g_api->gettop(L) >= 3 ? stringAt(L, 3) : L"";
    std::wstring filters = makeDialogFilter(filter);
    std::vector<wchar_t> path(32768, L'\0');
    OPENFILENAMEW ofn{}; ofn.lStructSize = sizeof(ofn); ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = filters.c_str(); ofn.lpstrFile = path.data(); ofn.nMaxFile = static_cast<DWORD>(path.size());
    ofn.lpstrTitle = title.c_str(); ofn.lpstrInitialDir = initialDirectory.empty() ? nullptr : initialDirectory.c_str();
    ofn.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
        (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    if (!ok) { g_api->pushnil(L); return 1; }
    std::string utf8 = wideToUtf8(path.data()); g_api->pushlstring(L, utf8.data(), utf8.size()); return 1;
}
static int openFileDialog(lua_State* L) { return fileDialog(L, false); }
static int saveFileDialog(lua_State* L) { return fileDialog(L, true); }
static int selectFolder(lua_State* L) {
    std::wstring title = g_api->gettop(L) >= 1 ? stringAt(L, 1) : L"Select Folder";
    HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool mustUninitialize = SUCCEEDED(comResult);
    BROWSEINFOW info{};
    info.hwndOwner = nullptr;
    info.lpszTitle = title.c_str();
    info.ulFlags = BIF_RETURNONLYFSDIRS | (comResult == RPC_E_CHANGED_MODE ? 0 : BIF_NEWDIALOGSTYLE);
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&info);
    if (!pidl) {
        if (mustUninitialize) CoUninitialize();
        g_api->pushnil(L);
        return 1;
    }
    std::vector<wchar_t> path(32768, L'\0');
    BOOL ok = SHGetPathFromIDListW(pidl, path.data());
    CoTaskMemFree(pidl);
    if (mustUninitialize) CoUninitialize();
    if (!ok) { g_api->pushnil(L); return 1; }
    std::string utf8 = wideToUtf8(path.data());
    g_api->pushlstring(L, utf8.data(), utf8.size());
    return 1;
}

static int messageBox(lua_State* L) {
    std::wstring text = stringAt(L, 1);
    std::wstring caption = g_api->gettop(L) >= 2 ? stringAt(L, 2) : L"Lua Application";
    UINT flags = g_api->gettop(L) >= 3 ? uint32At(L, 3) : MB_OK | MB_ICONINFORMATION;
    HWND owner = g_api->gettop(L) >= 4 ? getHandle(L, 4) : nullptr;
    g_api->pushinteger(L, MessageBoxW(owner, text.c_str(), caption.c_str(), flags)); return 1;
}
static int chooseColor(lua_State* L) {
    static COLORREF customColors[16]{};
    CHOOSECOLORW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_api->gettop(L) >= 2 ? getHandle(L, 2) : nullptr;
    dialog.rgbResult = g_api->gettop(L) >= 1 ? colorAt(L, 1) : RGB(255, 255, 255);
    dialog.lpCustColors = customColors;
    dialog.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&dialog)) { g_api->pushnil(L); return 1; }
    const lua_Integer value = (static_cast<lua_Integer>(GetRValue(dialog.rgbResult)) << 16) |
        (static_cast<lua_Integer>(GetGValue(dialog.rgbResult)) << 8) | GetBValue(dialog.rgbResult);
    g_api->pushinteger(L, value);
    return 1;
}
static int chooseFont(lua_State* L) {
    LOGFONTW font{};
    std::wstring initialFace = g_api->gettop(L) >= 1 ? stringAt(L, 1) : L"Segoe UI";
    int initialSize = g_api->gettop(L) >= 2 ? intAt(L, 2) : 10;
    if (initialSize < 1 || initialSize > 200) return g_api->error(L, "gui.chooseFont: size must be 1..200 points");
    std::wcsncpy(font.lfFaceName, initialFace.c_str(), LF_FACESIZE - 1);
    font.lfHeight = -MulDiv(initialSize, 96, 72);
    if (g_api->gettop(L) >= 3) font.lfWeight = g_api->toboolean(L, 3) ? FW_BOLD : FW_NORMAL;
    if (g_api->gettop(L) >= 4) font.lfItalic = g_api->toboolean(L, 4) ? TRUE : FALSE;
    CHOOSEFONTW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_api->gettop(L) >= 5 ? getHandle(L, 5) : nullptr;
    dialog.lpLogFont = &font;
    dialog.iPointSize = initialSize * 10;
    dialog.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_EFFECTS | CF_LIMITSIZE;
    dialog.nSizeMin = 1;
    dialog.nSizeMax = 200;
    if (!ChooseFontW(&dialog)) { g_api->pushnil(L); return 1; }
    std::string face = wideToUtf8(font.lfFaceName);
    g_api->pushlstring(L, face.data(), face.size());
    g_api->pushinteger(L, dialog.iPointSize / 10);
    g_api->pushboolean(L, font.lfWeight >= FW_BOLD);
    g_api->pushboolean(L, font.lfItalic != FALSE);
    const lua_Integer color = (static_cast<lua_Integer>(GetRValue(dialog.rgbColors)) << 16) |
        (static_cast<lua_Integer>(GetGValue(dialog.rgbColors)) << 8) | GetBValue(dialog.rgbColors);
    g_api->pushinteger(L, color);
    return 5;
}

static int setColor(lua_State* L) {
    HWND h = getHandle(L, 1); COLORREF text = colorAt(L, 2);
    COLORREF background = colorAt(L, 3);
    if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; }
    HBRUSH brush = CreateSolidBrush(background);
    if (!brush) { g_api->pushboolean(L, 0); return 1; }
    auto& state = g_ctx.colors[keyOf(h)];
    HBRUSH previous = state.brush;
    state.text = text; state.background = background; state.brush = brush;
    if (previous) DeleteObject(previous);
    HWND parent = GetParent(h); if (parent) InvalidateRect(parent, nullptr, TRUE); else InvalidateRect(h, nullptr, TRUE);
    g_api->pushboolean(L, 1); return 1;
}
static int setFont(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring face = g_api->gettop(L) >= 2 ? stringAt(L, 2) : L"Segoe UI";
    int size = g_api->gettop(L) >= 3 ? intAt(L, 3) : 10;
    bool bold = g_api->gettop(L) >= 4 && g_api->toboolean(L, 4);
    bool italic = g_api->gettop(L) >= 5 && g_api->toboolean(L, 5);
    if (!IsWindow(h) || size < 1 || size > 200) { g_api->pushboolean(L, 0); return 1; }
    HDC dc = GetDC(h);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(h, dc);
    if (dpi <= 0) dpi = 96;
    int height = -MulDiv(size, dpi, 72);
    HFONT font = CreateFontW(height, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, italic, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, face.c_str());
    if (!font) { g_api->pushboolean(L, 0); return 1; }
    auto& old = g_ctx.fonts[keyOf(h)];
    HFONT previous = old;
    old = font;
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    if (previous) DeleteObject(previous);
    g_api->pushboolean(L, 1); return 1;
}
static int setWindowIcon(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring path = stringAt(L, 2);
    if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; }
    HICON icon = static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
    if (!icon) { g_api->pushboolean(L, 0); return 1; }
    auto& old = g_ctx.icons[keyOf(h)];
    HICON previous = old;
    old = icon;
    SendMessageW(h, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
    SendMessageW(h, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
    if (previous) DestroyIcon(previous);
    g_api->pushboolean(L, 1); return 1;
}
static int setBitmap(lua_State* L) {
    HWND control = getHandle(L, 1);
    std::wstring path = stringAt(L, 2);
    if (!IsWindow(control) || !classIs(control, L"STATIC")) { g_api->pushboolean(L, 0); return 1; }
    HBITMAP bitmap = static_cast<HBITMAP>(LoadImageW(nullptr, path.c_str(), IMAGE_BITMAP, 0, 0,
        LR_LOADFROMFILE | LR_CREATEDIBSECTION));
    if (!bitmap) { g_api->pushboolean(L, 0); return 1; }
    HBITMAP old = reinterpret_cast<HBITMAP>(SendMessageW(control, STM_SETIMAGE, IMAGE_BITMAP,
        reinterpret_cast<LPARAM>(bitmap)));
    auto& stored = g_ctx.bitmaps[keyOf(control)];
    if (stored && stored != old) DeleteObject(stored);
    stored = bitmap;
    if (old && old != stored) DeleteObject(old);
    g_api->pushboolean(L, 1);
    return 1;
}
static int setControlIcon(lua_State* L) {
    HWND control = getHandle(L, 1);
    std::wstring path = stringAt(L, 2);
    if (!IsWindow(control) || !classIs(control, L"STATIC")) { g_api->pushboolean(L, 0); return 1; }
    HICON icon = static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, 0, 0,
        LR_LOADFROMFILE | LR_DEFAULTSIZE));
    if (!icon) { g_api->pushboolean(L, 0); return 1; }
    HICON old = reinterpret_cast<HICON>(SendMessageW(control, STM_SETIMAGE, IMAGE_ICON,
        reinterpret_cast<LPARAM>(icon)));
    auto& stored = g_ctx.icons[keyOf(control)];
    if (stored && stored != old) DestroyIcon(stored);
    stored = icon;
    if (old && old != stored) DestroyIcon(old);
    g_api->pushboolean(L, 1);
    return 1;
}

static int sendMessage(lua_State* L) {
    HWND h = getHandle(L, 1);
    double message = numberAt(L, 2);
    double wp = g_api->gettop(L) >= 3 ? numberAt(L, 3) : 0.0;
    double lp = g_api->gettop(L) >= 4 ? numberAt(L, 4) : 0.0;
    if (!IsWindow(h) || message < 0 || message > 0xFFFFFFFFu || std::floor(message) != message ||
        std::floor(wp) != wp || std::floor(lp) != lp ||
        wp < static_cast<double>(INT32_MIN) || wp > static_cast<double>(UINT32_MAX) ||
        lp < static_cast<double>(INT32_MIN) || lp > static_cast<double>(UINT32_MAX)) {
        g_api->pushnil(L);
        return 1;
    }
    LRESULT result = SendMessageW(h, static_cast<UINT>(message), static_cast<WPARAM>(static_cast<std::uint32_t>(wp)),
                                  static_cast<LPARAM>(static_cast<std::uint32_t>(lp)));
    g_api->pushinteger(L, static_cast<lua_Integer>(result));
    return 1;
}
static int postMessage(lua_State* L) {
    HWND h = getHandle(L, 1);
    double message = numberAt(L, 2);
    double wp = g_api->gettop(L) >= 3 ? numberAt(L, 3) : 0.0;
    double lp = g_api->gettop(L) >= 4 ? numberAt(L, 4) : 0.0;
    if (!IsWindow(h) || message < 0 || message > 0xFFFFFFFFu || std::floor(message) != message ||
        std::floor(wp) != wp || std::floor(lp) != lp ||
        wp < static_cast<double>(INT32_MIN) || wp > static_cast<double>(UINT32_MAX) ||
        lp < static_cast<double>(INT32_MIN) || lp > static_cast<double>(UINT32_MAX)) {
        g_api->pushboolean(L, 0);
        return 1;
    }
    g_api->pushboolean(L, PostMessageW(h, static_cast<UINT>(message),
        static_cast<WPARAM>(static_cast<std::uint32_t>(wp)),
        static_cast<LPARAM>(static_cast<std::uint32_t>(lp))) != FALSE);
    return 1;
}
static int getSystemMetric(lua_State* L) {
    int index = intAt(L, 1);
    g_api->pushinteger(L, GetSystemMetrics(index));
    return 1;
}
static int getDpi(lua_State* L) {
    HWND h = getHandle(L, 1);
    using GetDpiForWindowFn = UINT (WINAPI*)(HWND);
    auto fn = getProcAddressSafe<GetDpiForWindowFn>(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    UINT dpi = (IsWindow(h) && fn) ? fn(h) : 0;
    if (!dpi && IsWindow(h)) {
        HDC dc = GetDC(h);
        if (dc) { dpi = static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSY)); ReleaseDC(h, dc); }
    }
    if (dpi) g_api->pushinteger(L, dpi); else g_api->pushnil(L);
    return 1;
}
static int getKeyState(lua_State* L) {
    int key = intAt(L, 1);
    if (key < 0 || key > 255) { g_api->pushboolean(L, 0); return 1; }
    g_api->pushboolean(L, (GetAsyncKeyState(key) & 0x8000) != 0);
    return 1;
}
static int captureMouse(lua_State* L) {
    HWND h = getHandle(L, 1);
    if (!IsWindow(h)) { g_api->pushnil(L); return 1; }
    HWND old = SetCapture(h);
    if (old) pushHandle(L, old); else g_api->pushnil(L);
    return 1;
}
static int releaseMouse(lua_State* L) {
    HWND h = getHandle(L, 1);
    bool released = IsWindow(h) && GetCapture() == h;
    if (released) ReleaseCapture();
    g_api->pushboolean(L, released);
    return 1;
}
static int setCursor(lua_State* L) {
    const WORD cursorId = wordAt(L, 1);
    HCURSOR cursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(cursorId));
    if (!cursor) { g_api->pushboolean(L, 0); return 1; }
    SetCursor(cursor);
    g_api->pushboolean(L, 1);
    return 1;
}
static int getCursorPos(lua_State* L) {
    POINT point{};
    if (!GetCursorPos(&point)) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, point.x); g_api->pushinteger(L, point.y);
    return 2;
}
static int setCursorPos(lua_State* L) {
    int x = intAt(L, 1), y = intAt(L, 2);
    g_api->pushboolean(L, SetCursorPos(x, y) != FALSE);
    return 1;
}

static int adjustWindowRect(lua_State* L) {
    int width = intAt(L, 1), height = intAt(L, 2);
    DWORD style = g_api->gettop(L) >= 3 ? uint32At(L, 3) : WS_OVERLAPPEDWINDOW;
    DWORD exStyle = g_api->gettop(L) >= 4 ? uint32At(L, 4) : 0;
    BOOL hasMenu = g_api->gettop(L) >= 5 && g_api->toboolean(L, 5);
    RECT r{0, 0, width, height};
    if (width <= 0 || height <= 0 || !AdjustWindowRectEx(&r, style, hasMenu, exStyle)) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, r.left); g_api->pushinteger(L, r.top);
    g_api->pushinteger(L, r.right - r.left); g_api->pushinteger(L, r.bottom - r.top);
    return 4;
}

static int setTopmost(lua_State* L) {
    HWND h = getHandle(L, 1); bool value = g_api->gettop(L) >= 2 && g_api->toboolean(L, 2);
    g_api->pushboolean(L, IsWindow(h) && SetWindowPos(h, value ? HWND_TOPMOST : HWND_NOTOPMOST,
        0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE)); return 1;
}
static int setOpacity(lua_State* L) {
    HWND h = getHandle(L, 1); int alpha = intAt(L, 2);
    if (!IsWindow(h) || alpha < 0 || alpha > 255) { g_api->pushboolean(L, 0); return 1; }
    LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE); SetWindowLongPtrW(h, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    g_api->pushboolean(L, SetLayeredWindowAttributes(h, 0, static_cast<BYTE>(alpha), LWA_ALPHA)); return 1;
}

static HDC acquireDrawDC(HWND h, bool& release) {
    if (g_paintWindow == h && g_paintDC) { release = false; return g_paintDC; }
    release = true; return GetDC(h);
}
static int drawLine(lua_State* L) {
    HWND h = getHandle(L, 1); int x1 = intAt(L, 2), y1 = intAt(L, 3);
    int x2 = intAt(L, 4), y2 = intAt(L, 5);
    COLORREF color = colorAt(L, 6);
    int width = g_api->gettop(L) >= 7 ? intAt(L, 7) : 1;
    if (!IsWindow(h) || width < 1 || width > 64) { g_api->pushboolean(L, 0); return 1; }
    bool release = false; HDC dc = acquireDrawDC(h, release); HPEN pen = CreatePen(PS_SOLID, width, color);
    if (!dc || !pen) {
        if (pen) DeleteObject(pen);
        if (release && dc) ReleaseDC(h, dc);
        g_api->pushboolean(L, 0); return 1;
    }
    HGDIOBJ old = SelectObject(dc, pen);
    if (!old || old == HGDI_ERROR) { DeleteObject(pen); if (release) ReleaseDC(h, dc); g_api->pushboolean(L, 0); return 1; }
    MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x2, y2);
    SelectObject(dc, old); DeleteObject(pen); if (release) ReleaseDC(h, dc);
    g_api->pushboolean(L, 1); return 1;
}
static int drawShape(lua_State* L, int kind) {
    HWND h = getHandle(L, 1); int x = intAt(L, 2), y = intAt(L, 3);
    int w = intAt(L, 4), ht = intAt(L, 5);
    COLORREF color = colorAt(L, 6);
    if (!IsWindow(h) || w < 0 || ht < 0) { g_api->pushboolean(L, 0); return 1; }
    bool release = false; HDC dc = acquireDrawDC(h, release);
    HBRUSH brush = (kind == 1 || kind == 3) ? CreateSolidBrush(color) : static_cast<HBRUSH>(GetStockObject(NULL_BRUSH));
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    if (!dc || !brush || !pen) {
        if (kind == 1 || kind == 3) if (brush) DeleteObject(brush);
        if (pen) DeleteObject(pen);
        if (release && dc) ReleaseDC(h, dc);
        g_api->pushboolean(L, 0); return 1;
    }
    HGDIOBJ oldBrush = SelectObject(dc, brush), oldPen = SelectObject(dc, pen);
    if (!oldBrush || !oldPen || oldBrush == HGDI_ERROR || oldPen == HGDI_ERROR) {
        if (oldBrush && oldBrush != HGDI_ERROR) SelectObject(dc, oldBrush);
        if (oldPen && oldPen != HGDI_ERROR) SelectObject(dc, oldPen);
        if (kind == 1 || kind == 3) DeleteObject(brush);
        DeleteObject(pen);
        if (release) ReleaseDC(h, dc);
        g_api->pushboolean(L, 0); return 1;
    }
    if (kind <= 1) Rectangle(dc, x, y, x + w, y + ht); else Ellipse(dc, x, y, x + w, y + ht);
    SelectObject(dc, oldBrush); SelectObject(dc, oldPen);
    if (kind == 1 || kind == 3) DeleteObject(brush);
    DeleteObject(pen);
    if (release) ReleaseDC(h, dc);
    g_api->pushboolean(L, 1); return 1;
}
static int drawRect(lua_State* L) { return drawShape(L, 0); }
static int fillRect(lua_State* L) { return drawShape(L, 1); }
static int drawEllipse(lua_State* L) { return drawShape(L, 2); }
static int fillEllipse(lua_State* L) { return drawShape(L, 3); }
static int drawText(lua_State* L) {
    HWND h = getHandle(L, 1); std::wstring text = stringAt(L, 2);
    int x = intAt(L, 3), y = intAt(L, 4);
    COLORREF color = colorAt(L, 5);
    if (!IsWindow(h)) { g_api->pushboolean(L, 0); return 1; }
    if (text.size() > static_cast<std::size_t>(INT_MAX)) { g_api->pushboolean(L, 0); return 1; }
    bool release = false; HDC dc = acquireDrawDC(h, release);
    if (!dc) { g_api->pushboolean(L, 0); return 1; }
    SetTextColor(dc, color); SetBkMode(dc, TRANSPARENT);
    BOOL ok = TextOutW(dc, x, y, text.c_str(), static_cast<int>(text.size()));
    if (release) ReleaseDC(h, dc);
    g_api->pushboolean(L, ok != FALSE); return 1;
}
static int clearCanvas(lua_State* L) {
    HWND h = getHandle(L, 1); COLORREF color = colorAt(L, 2);
    RECT rect{}; if (!IsWindow(h) || !GetClientRect(h, &rect)) { g_api->pushboolean(L, 0); return 1; }
    bool release = false; HDC dc = acquireDrawDC(h, release); HBRUSH brush = CreateSolidBrush(color);
    if (!dc || !brush) { if (brush) DeleteObject(brush); if (release && dc) ReleaseDC(h, dc); g_api->pushboolean(L, 0); return 1; }
    BOOL ok = FillRect(dc, &rect, brush); DeleteObject(brush); if (release) ReleaseDC(h, dc);
    g_api->pushboolean(L, ok != FALSE); return 1;
}

static int clipboardSet(lua_State* L) {
    std::wstring text = stringAt(L, 1);
    if (!OpenClipboard(nullptr)) { g_api->pushboolean(L, 0); return 1; }
    EmptyClipboard(); SIZE_T bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!memory) { CloseClipboard(); g_api->pushboolean(L, 0); return 1; }
    void* destination = GlobalLock(memory);
    if (!destination) { GlobalFree(memory); CloseClipboard(); g_api->pushboolean(L, 0); return 1; }
    std::memcpy(destination, text.c_str(), bytes); GlobalUnlock(memory);
    bool ok = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
    if (!ok) GlobalFree(memory);
    CloseClipboard();
    g_api->pushboolean(L, ok);
    return 1;
}
static int clipboardGet(lua_State* L) {
    if (!OpenClipboard(nullptr)) { g_api->pushnil(L); return 1; }
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    if (!data) { CloseClipboard(); g_api->pushnil(L); return 1; }
    const wchar_t* text = static_cast<const wchar_t*>(GlobalLock(data));
    if (!text) { CloseClipboard(); g_api->pushnil(L); return 1; }
    std::string utf8 = wideToUtf8(text); GlobalUnlock(data); CloseClipboard();
    g_api->pushlstring(L, utf8.data(), utf8.size()); return 1;
}

static void cleanupGui(lua_State* L) {
    if (!g_api || (g_ctx.state && g_ctx.state != L)) return;
    std::vector<HWND> windows(g_ctx.windows.begin(), g_ctx.windows.end());
    for (HWND hwnd : windows) if (IsWindow(hwnd)) DestroyWindow(hwnd);
    for (auto& item : g_ctx.callbacks) g_api->unref(L, REGISTRY_INDEX, item.second);
    g_ctx.callbacks.clear();
    for (auto& item : g_ctx.colors) if (item.second.brush) DeleteObject(item.second.brush);
    g_ctx.colors.clear();
    for (auto& item : g_ctx.fonts) if (item.second) DeleteObject(item.second);
    g_ctx.fonts.clear();
    for (auto& item : g_ctx.icons) if (item.second) DestroyIcon(item.second);
    g_ctx.icons.clear();
    for (auto& item : g_ctx.bitmaps) if (item.second) DeleteObject(item.second);
    g_ctx.bitmaps.clear();
    g_ctx.sizeConstraints.clear();
    for (HMENU menu : g_ctx.menus) if (menu) DestroyMenu(menu);
    g_ctx.menus.clear();
    g_ctx.windows.clear();
    g_ctx.tooltipStrings.clear();
    if (g_ctx.richEditModule) { FreeLibrary(g_ctx.richEditModule); g_ctx.richEditModule = nullptr; }
    g_ctx.state = nullptr;
    g_api = nullptr;
}

extern "C" __declspec(dllexport) int __cdecl luaopen_gui(lua_State* L) {
    const LuaApi* api = findApi();
    if (!api) return 0;
    if (g_ctx.state && g_ctx.state != L) cleanupGui(g_ctx.state);
    g_api = api;
    g_ctx.state = L;
    if (!ensureWindowClasses()) {
        g_ctx.state = nullptr;
        g_api = nullptr;
        return api->error(L, "gui: InitCommonControlsEx/RegisterClassExW failed (Win32 error %lu)",
                          static_cast<unsigned long>(GetLastError()));
    }
    g_api->createtable(L, 0, 180);
#define GUI_FUNC(luaName, fn) addFunction(L, luaName, fn)
    GUI_FUNC("createWindow", createWindow); GUI_FUNC("createWindowEx", createWindowEx);
    GUI_FUNC("createCanvas", createCanvas); GUI_FUNC("createCustomControl", createCustomControl); GUI_FUNC("createButton", createButton); GUI_FUNC("createDefaultButton", createDefaultButton);
    GUI_FUNC("createLabel", createLabel); GUI_FUNC("createEdit", createEdit); GUI_FUNC("createMultilineEdit", createMultilineEdit);
    GUI_FUNC("createPasswordEdit", createPasswordEdit); GUI_FUNC("createCheckBox", createCheckBox); GUI_FUNC("createRadioButton", createRadioButton);
    GUI_FUNC("createGroupBox", createGroupBox); GUI_FUNC("createComboBox", createComboBox); GUI_FUNC("createEditableComboBox", createEditableComboBox);
    GUI_FUNC("createListBox", createListBox); GUI_FUNC("createProgressBar", createProgressBar); GUI_FUNC("createTrackBar", createTrackBar);
    GUI_FUNC("createTabControl", createTabControl); GUI_FUNC("createListView", createListView); GUI_FUNC("createTreeView", createTreeView);
    GUI_FUNC("createDateTime", createDateTime); GUI_FUNC("createMonthCalendar", createMonthCalendar); GUI_FUNC("createUpDown", createUpDown);
    GUI_FUNC("createIPAddress", createIPAddress); GUI_FUNC("createHotKey", createHotKey); GUI_FUNC("createScrollBar", createScrollBar);
    GUI_FUNC("createPicture", createPicture); GUI_FUNC("createIconView", createIconView);
    GUI_FUNC("createStatusBar", createStatusBar); GUI_FUNC("createToolbar", createToolbar); GUI_FUNC("createToolTip", createToolTip);
    GUI_FUNC("toolbarAddButton", toolbarAddButton); GUI_FUNC("toolbarAddSeparator", toolbarAddSeparator); GUI_FUNC("setToolTip", setToolTip); GUI_FUNC("setStatusText", setStatusText);
    GUI_FUNC("setDate", setDate); GUI_FUNC("getDate", getDate); GUI_FUNC("setHotKey", setHotKey); GUI_FUNC("getHotKey", getHotKey);
    GUI_FUNC("createRichEdit", createRichEdit);
    GUI_FUNC("showWindow", showWindow); GUI_FUNC("hideWindow", hideWindow); GUI_FUNC("destroyWindow", destroyWindow);
    GUI_FUNC("closeWindow", closeWindow); GUI_FUNC("setText", setText); GUI_FUNC("getText", getText);
    GUI_FUNC("setTitle", setTitle); GUI_FUNC("getTitle", getTitle); GUI_FUNC("setVisible", setVisible); GUI_FUNC("isVisible", isVisible);
    GUI_FUNC("setEnabled", setEnabled); GUI_FUNC("isEnabled", isEnabled); GUI_FUNC("setFocus", setFocus); GUI_FUNC("bringToFront", bringToFront);
    GUI_FUNC("centerWindow", centerWindow); GUI_FUNC("setPosition", setPosition); GUI_FUNC("setSize", setSize); GUI_FUNC("setRect", setRect);
    GUI_FUNC("setMinimumSize", setMinimumSize); GUI_FUNC("setMaximumSize", setMaximumSize); GUI_FUNC("clearSizeConstraints", clearSizeConstraints);
    GUI_FUNC("getRect", getRect); GUI_FUNC("getClientRect", getClientRect); GUI_FUNC("getClientSize", getClientSize); GUI_FUNC("isWindow", isWindow); GUI_FUNC("getClassName", getClassName); GUI_FUNC("getWindowThreadId", getWindowThreadId); GUI_FUNC("getParent", getParent); GUI_FUNC("setParent", setParent); GUI_FUNC("getStyle", getStyle); GUI_FUNC("setStyle", setStyle); GUI_FUNC("invalidate", invalidate); GUI_FUNC("update", update);
    GUI_FUNC("setCheck", setCheck); GUI_FUNC("getCheck", getCheck); GUI_FUNC("addItem", addItem); GUI_FUNC("clearItems", clearItems);
    GUI_FUNC("setSelection", setSelection); GUI_FUNC("getSelection", getSelection); GUI_FUNC("setRange", setRange); GUI_FUNC("getRange", getRange); GUI_FUNC("setValue", setValue);
    GUI_FUNC("getValue", getValue); GUI_FUNC("listViewAddColumn", listViewAddColumn); GUI_FUNC("listViewAddItem", listViewAddItem);
    GUI_FUNC("listViewSetSubItem", listViewSetSubItem); GUI_FUNC("listViewClear", listViewClear); GUI_FUNC("listViewGetSelected", listViewGetSelected);
    GUI_FUNC("listViewGetText", listViewGetText); GUI_FUNC("listViewSetSelected", listViewSetSelected); GUI_FUNC("listViewDeleteItem", listViewDeleteItem);
    GUI_FUNC("tabAddItem", tabAddItem); GUI_FUNC("treeAddItem", treeAddItem); GUI_FUNC("treeGetSelected", treeGetSelected);
    GUI_FUNC("treeGetParent", treeGetParent); GUI_FUNC("treeGetText", treeGetText); GUI_FUNC("treeSetText", treeSetText);
    GUI_FUNC("treeDeleteItem", treeDeleteItem); GUI_FUNC("treeExpand", treeExpand); GUI_FUNC("treeSelect", treeSelect); GUI_FUNC("setBuddy", setBuddy);
    GUI_FUNC("on", registerEvent); GUI_FUNC("onClick", onClick); GUI_FUNC("onChange", onChange); GUI_FUNC("onClose", onClose);
    GUI_FUNC("onInput", onInput); GUI_FUNC("onDestroy", onDestroy); GUI_FUNC("onMenu", onMenu);
    GUI_FUNC("onDropFiles", onDropFiles); GUI_FUNC("enableFileDrop", enableFileDrop);
    GUI_FUNC("registerHotKey", registerHotKey); GUI_FUNC("unregisterHotKey", unregisterHotKey);
    GUI_FUNC("onHotKey", onHotKey); GUI_FUNC("onScroll", onScroll);
    GUI_FUNC("onResize", onResize); GUI_FUNC("onKeyDown", onKeyDown); GUI_FUNC("onKeyUp", onKeyUp);
    GUI_FUNC("onSysKeyDown", onSysKeyDown); GUI_FUNC("onSysKeyUp", onSysKeyUp); GUI_FUNC("onDpiChanged", onDpiChanged); GUI_FUNC("onSelect", onSelect);
    GUI_FUNC("onTimer", onTimer); GUI_FUNC("onPaint", onPaint); GUI_FUNC("onMouseDown", onMouseDown); GUI_FUNC("onMouseUp", onMouseUp);
    GUI_FUNC("onMouseMove", onMouseMove); GUI_FUNC("onMouseWheel", onMouseWheel); GUI_FUNC("onMouseHWheel", onMouseHWheel); GUI_FUNC("onDoubleClick", onDoubleClick);
    GUI_FUNC("onChar", onChar); GUI_FUNC("onFocus", onFocus); GUI_FUNC("onBlur", onBlur);
    GUI_FUNC("onCommand", onCommand); GUI_FUNC("onNotify", onNotify); GUI_FUNC("unbind", unbind);
    GUI_FUNC("setTimer", setTimer); GUI_FUNC("killTimer", killTimer); GUI_FUNC("messageLoop", messageLoop);
    GUI_FUNC("pumpMessages", pumpMessages); GUI_FUNC("postQuit", postQuit);
    GUI_FUNC("createMenu", createMenu); GUI_FUNC("createPopupMenu", createPopupMenu); GUI_FUNC("appendMenu", appendMenu);
    GUI_FUNC("appendSubMenu", appendSubMenu); GUI_FUNC("appendSeparator", appendSeparator); GUI_FUNC("setMenu", setMenu);
    GUI_FUNC("checkMenuItem", checkMenuItem); GUI_FUNC("enableMenuItem", enableMenuItem);
    GUI_FUNC("messageBox", messageBox); GUI_FUNC("openFileDialog", openFileDialog); GUI_FUNC("saveFileDialog", saveFileDialog);
    GUI_FUNC("chooseColor", chooseColor); GUI_FUNC("chooseFont", chooseFont);
    GUI_FUNC("selectFolder", selectFolder); GUI_FUNC("setColor", setColor); GUI_FUNC("setFont", setFont); GUI_FUNC("setWindowIcon", setWindowIcon);
    GUI_FUNC("setTopmost", setTopmost); GUI_FUNC("setOpacity", setOpacity); GUI_FUNC("setBitmap", setBitmap); GUI_FUNC("setControlIcon", setControlIcon);
    GUI_FUNC("sendMessage", sendMessage); GUI_FUNC("postMessage", postMessage); GUI_FUNC("getSystemMetric", getSystemMetric);
    GUI_FUNC("getDpi", getDpi); GUI_FUNC("getKeyState", getKeyState); GUI_FUNC("captureMouse", captureMouse); GUI_FUNC("releaseMouse", releaseMouse);
    GUI_FUNC("setCursor", setCursor); GUI_FUNC("getCursorPos", getCursorPos); GUI_FUNC("setCursorPos", setCursorPos);
    GUI_FUNC("adjustWindowRect", adjustWindowRect);
    GUI_FUNC("drawLine", drawLine); GUI_FUNC("drawRect", drawRect); GUI_FUNC("fillRect", fillRect);
    GUI_FUNC("drawEllipse", drawEllipse); GUI_FUNC("fillEllipse", fillEllipse); GUI_FUNC("drawText", drawText); GUI_FUNC("clearCanvas", clearCanvas);
    GUI_FUNC("clipboardSet", clipboardSet); GUI_FUNC("clipboardGet", clipboardGet);
#undef GUI_FUNC

    const struct { const char* name; lua_Integer value; } constants[] = {
        {"MB_OK", MB_OK}, {"MB_OKCANCEL", MB_OKCANCEL}, {"MB_YESNO", MB_YESNO}, {"MB_YESNOCANCEL", MB_YESNOCANCEL},
        {"MB_ICONINFORMATION", MB_ICONINFORMATION}, {"MB_ICONWARNING", MB_ICONWARNING}, {"MB_ICONERROR", MB_ICONERROR},
        {"MB_ICONQUESTION", MB_ICONQUESTION}, {"IDOK", IDOK}, {"IDCANCEL", IDCANCEL}, {"IDYES", IDYES}, {"IDNO", IDNO},
        {"SW_SHOW", SW_SHOW}, {"SW_HIDE", SW_HIDE}, {"SW_MINIMIZE", SW_MINIMIZE}, {"SW_MAXIMIZE", SW_MAXIMIZE},
        {"WS_OVERLAPPEDWINDOW", WS_OVERLAPPEDWINDOW}, {"WS_POPUP", WS_POPUP}, {"WS_CHILD", WS_CHILD},
        {"WS_VISIBLE", WS_VISIBLE}, {"WS_DISABLED", WS_DISABLED}, {"WS_BORDER", WS_BORDER}, {"WS_CAPTION", WS_CAPTION},
        {"WS_THICKFRAME", WS_THICKFRAME}, {"WS_MINIMIZEBOX", WS_MINIMIZEBOX}, {"WS_MAXIMIZEBOX", WS_MAXIMIZEBOX},
        {"BS_PUSHBUTTON", BS_PUSHBUTTON}, {"BS_DEFPUSHBUTTON", BS_DEFPUSHBUTTON}, {"BS_AUTOCHECKBOX", BS_AUTOCHECKBOX},
        {"BS_AUTORADIOBUTTON", BS_AUTORADIOBUTTON}, {"BS_CHECKBOX", BS_CHECKBOX}, {"BS_RADIOBUTTON", BS_RADIOBUTTON},
        {"BS_GROUPBOX", BS_GROUPBOX}, {"ES_MULTILINE", ES_MULTILINE}, {"ES_PASSWORD", ES_PASSWORD},
        {"ES_READONLY", ES_READONLY}, {"ES_NUMBER", ES_NUMBER}, {"ES_WANTRETURN", ES_WANTRETURN},
        {"WS_TABSTOP", WS_TABSTOP}, {"WS_GROUP", WS_GROUP}, {"WS_CLIPCHILDREN", WS_CLIPCHILDREN},
        {"WS_CLIPSIBLINGS", WS_CLIPSIBLINGS}, {"WS_SYSMENU", WS_SYSMENU}, {"WS_VSCROLL", WS_VSCROLL},
        {"WS_HSCROLL", WS_HSCROLL}, {"WS_EX_TOPMOST", WS_EX_TOPMOST}, {"WS_EX_TOOLWINDOW", WS_EX_TOOLWINDOW},
        {"CBS_DROPDOWN", CBS_DROPDOWN}, {"CBS_DROPDOWNLIST", CBS_DROPDOWNLIST}, {"CBS_SORT", CBS_SORT},
        {"LBS_MULTIPLESEL", LBS_MULTIPLESEL}, {"LBS_EXTENDEDSEL", LBS_EXTENDEDSEL},
        {"LVS_REPORT", LVS_REPORT}, {"LVS_ICON", LVS_ICON}, {"LVS_LIST", LVS_LIST},
        {"TVS_HASLINES", TVS_HASLINES}, {"TVS_HASBUTTONS", TVS_HASBUTTONS},
        {"TBS_AUTOTICKS", TBS_AUTOTICKS}, {"SBS_HORZ", SBS_HORZ}, {"SBS_VERT", SBS_VERT},
        {"SM_CXSCREEN", SM_CXSCREEN}, {"SM_CYSCREEN", SM_CYSCREEN}, {"SM_CXVSCROLL", SM_CXVSCROLL},
        {"SM_CYHSCROLL", SM_CYHSCROLL}, {"SM_CYCAPTION", SM_CYCAPTION}, {"SM_CYMENU", SM_CYMENU},
        {"SM_CXFRAME", SM_CXFRAME}, {"SM_CYFRAME", SM_CYFRAME},
        {"MB_DEFAULT_DESKTOP_ONLY", MB_DEFAULT_DESKTOP_ONLY},
        {"MOD_ALT", MOD_ALT}, {"MOD_CONTROL", MOD_CONTROL}, {"MOD_SHIFT", MOD_SHIFT},
        {"MOD_WIN", MOD_WIN}, {"MOD_NOREPEAT", MOD_NOREPEAT},
        {"NM_CLICK", static_cast<std::int32_t>(NM_CLICK)},
        {"NM_DBLCLK", static_cast<std::int32_t>(NM_DBLCLK)},
        {"NM_CUSTOMDRAW", static_cast<std::int32_t>(NM_CUSTOMDRAW)},
        {"LVN_ITEMCHANGING", static_cast<std::int32_t>(LVN_ITEMCHANGING)},
        {"LVN_ITEMCHANGED", static_cast<std::int32_t>(LVN_ITEMCHANGED)},
        {"LVN_COLUMNCLICK", static_cast<std::int32_t>(LVN_COLUMNCLICK)},
        {"LVN_ITEMACTIVATE", static_cast<std::int32_t>(LVN_ITEMACTIVATE)},
        {"TVN_SELCHANGINGW", static_cast<std::int32_t>(TVN_SELCHANGINGW)},
        {"TVN_SELCHANGEDW", static_cast<std::int32_t>(TVN_SELCHANGEDW)},
        {"TVN_ITEMEXPANDEDW", static_cast<std::int32_t>(TVN_ITEMEXPANDEDW)},
        {"TCN_SELCHANGING", static_cast<std::int32_t>(TCN_SELCHANGING)},
        {"TCN_SELCHANGE", static_cast<std::int32_t>(TCN_SELCHANGE)},
        {"DTN_DATETIMECHANGE", static_cast<std::int32_t>(DTN_DATETIMECHANGE)},
        {"UDN_DELTAPOS", static_cast<std::int32_t>(UDN_DELTAPOS)},
        {"IPN_FIELDCHANGED", static_cast<std::int32_t>(IPN_FIELDCHANGED)},
        {"SB_LINEUP", SB_LINEUP}, {"SB_LINEDOWN", SB_LINEDOWN},
        {"SB_PAGEUP", SB_PAGEUP}, {"SB_PAGEDOWN", SB_PAGEDOWN},
        {"SB_THUMBPOSITION", SB_THUMBPOSITION}, {"SB_THUMBTRACK", SB_THUMBTRACK},
        {"SB_TOP", SB_TOP}, {"SB_BOTTOM", SB_BOTTOM}, {"SB_ENDSCROLL", SB_ENDSCROLL},
        {"IDC_ARROW", 32512}, {"IDC_IBEAM", 32513}, {"IDC_WAIT", 32514},
        {"IDC_CROSS", 32515}, {"IDC_UPARROW", 32516}, {"IDC_SIZEWE", 32644},
        {"IDC_SIZENS", 32645}, {"IDC_SIZEALL", 32646}, {"IDC_NO", 32648},
        {"IDC_HAND", 32649}, {"IDC_HELP", 32651}
    };
    for (const auto& item : constants) addConstant(L, item.name, item.value);
    g_api->pushvalue(L, -1); g_api->setglobal(L, "gui");
    return 1;
}

extern "C" __declspec(dllexport) void __cdecl LuaRuntime_GuiCleanup(lua_State* L) {
    cleanupGui(L);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_instance = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}
