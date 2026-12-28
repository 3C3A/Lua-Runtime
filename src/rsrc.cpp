#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <climits>
#include <cmath>
#include <string>
#include <vector>
#include <utility>
#include "lua_module_api.h"

// rsrc.dll reads named or integer RT_RCDATA resources from the PE image that
// owns the currently executing Lua script. It never returns status text in
// place of resource bytes: a missing resource returns nil.
static const LuaApi* g_api = nullptr;
static HMODULE g_targetModule = nullptr;
static constexpr WORD RT_RCDATA_ID = 10;

template <typename Function>
static Function getProcAddressSafe(HMODULE module, const char* name) {
    FARPROC address = module ? GetProcAddress(module, name) : nullptr;
    Function function = nullptr;
    static_assert(sizeof(function) == sizeof(address), "Windows function pointer sizes must match");
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

static const LuaApi* findRuntimeApi(HMODULE* owner) {
    if (owner) *owner = nullptr;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) return nullptr;

    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    const LuaApi* result = nullptr;
    if (Module32FirstW(snapshot, &entry)) {
        do {
            auto getter = getProcAddressSafe<LuaRuntimeGetApiFn>(entry.hModule, "LuaRuntime_GetLuaAPI");
            if (!getter) getter = getProcAddressSafe<LuaRuntimeGetApiFn>(entry.hModule, "_LuaRuntime_GetLuaAPI");
            if (getter) {
                result = getter();
                if (result) {
                    if (owner) *owner = entry.hModule;
                    break;
                }
            }
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}

static HMODULE findResourceOwner() {
    // The runtime getter returns the exact PE image selected by lua.cpp:
    // the host EXE for normal scripts, or the packaged EXE/DLL for embedded scripts.
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snapshot != INVALID_HANDLE_VALUE) {
        MODULEENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        HMODULE result = nullptr;
        if (Module32FirstW(snapshot, &entry)) {
            do {
                using ResourceModuleFn = HMODULE (__cdecl*)();
                auto getter = getProcAddressSafe<ResourceModuleFn>(entry.hModule, "LuaRuntime_GetResourceModule");
                if (!getter) getter = getProcAddressSafe<ResourceModuleFn>(entry.hModule, "_LuaRuntime_GetResourceModule");
                if (getter) {
                    HMODULE candidate = getter();
                    if (candidate) { result = candidate; break; }
                }
            } while (Module32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
        if (result) return result;
    }
    // A normal EXE script always stores its resources in the process image.
    return GetModuleHandleW(nullptr);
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

struct ResourceKey {
    bool byId = false;
    WORD id = 0;
    std::wstring name;
};

static bool getResourceKey(lua_State* L, int index, ResourceKey& key) {
    int type = g_api->type(L, index);
    if (type == 3) { // LUA_TNUMBER
        int isNumber = 0;
        double value = g_api->tonumberx(L, index, &isNumber);
        if (!isNumber || !std::isfinite(value) || value < 1 || value > 65535 || std::floor(value) != value)
            return false;
        key.byId = true;
        key.id = static_cast<WORD>(value);
        return true;
    }
    if (type != 4) return false; // LUA_TSTRING
    std::size_t length = 0;
    const char* raw = g_api->checklstring(L, index, &length);
    if (!raw || length == 0) return false;
    key.name = utf8ToWide(raw, length);
    return !key.name.empty() && key.name.find(L'\0') == std::wstring::npos;
}

static LPCWSTR resourceName(const ResourceKey& key) {
    return key.byId ? MAKEINTRESOURCEW(key.id) : key.name.c_str();
}

static HRSRC findRsrc(HMODULE module, const ResourceKey& key) {
    if (!module) return nullptr;
    return FindResourceW(module, resourceName(key), MAKEINTRESOURCEW(RT_RCDATA_ID));
}

static bool pushResourceBytes(lua_State* L, HMODULE module, const ResourceKey& key) {
    HRSRC resource = findRsrc(module, key);
    if (!resource) return false;
    HGLOBAL loaded = LoadResource(module, resource);
    if (!loaded) return false;
    const void* bytes = LockResource(loaded);
    DWORD size = SizeofResource(module, resource);
    if (!bytes && size != 0) return false;
    // lua_pushlstring copies the contents, so the PE resource can be released
    // or an external PE image can be unloaded immediately after this call.
    g_api->pushlstring(L, size ? static_cast<const char*>(bytes) : "", size);
    return true;
}

static int resourceArgumentIndex(lua_State* L) {
    return (g_api->gettop(L) >= 2 && g_api->type(L, 1) == 5) ? 2 : 1;
}

static int readResource(lua_State* L) {
    ResourceKey key;
    if (!getResourceKey(L, resourceArgumentIndex(L), key)) {
        g_api->pushnil(L);
        return 1;
    }
    if (!pushResourceBytes(L, g_targetModule, key)) g_api->pushnil(L);
    return 1;
}

static int requireResource(lua_State* L) {
    ResourceKey key;
    if (!getResourceKey(L, resourceArgumentIndex(L), key))
        return g_api->error(L, "rsrc.require: expected a resource name or integer ID (1..65535)");
    if (!pushResourceBytes(L, g_targetModule, key))
        return g_api->error(L, "rsrc.require: resource was not found in the current PE image");
    return 1;
}

static bool pushUtf8Text(lua_State* L, const char* bytes, std::size_t size) {
    if (!bytes && size != 0) return false;
    std::size_t offset = 0;
    if (size >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
        static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) offset = 3;
    const char* text = bytes ? bytes + offset : "";
    const std::size_t length = size - offset;
    if (length > static_cast<std::size_t>(INT_MAX) ||
        (length && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text,
                                       static_cast<int>(length), nullptr, 0) <= 0)) return false;
    g_api->pushlstring(L, text, length);
    return true;
}

static int readTextResource(lua_State* L) {
    ResourceKey key;
    if (!getResourceKey(L, resourceArgumentIndex(L), key)) {
        g_api->pushnil(L);
        g_api->pushstring(L, "invalid resource name or ID");
        return 2;
    }
    HRSRC resource = findRsrc(g_targetModule, key);
    if (!resource) {
        g_api->pushnil(L);
        g_api->pushstring(L, "resource not found");
        return 2;
    }
    HGLOBAL loaded = LoadResource(g_targetModule, resource);
    if (!loaded) {
        g_api->pushnil(L);
        g_api->pushstring(L, "LoadResource failed");
        return 2;
    }
    const char* bytes = static_cast<const char*>(LockResource(loaded));
    const DWORD size = SizeofResource(g_targetModule, resource);
    if (!pushUtf8Text(L, bytes, size)) {
        g_api->pushnil(L);
        g_api->pushstring(L, "resource is not valid UTF-8 text");
        return 2;
    }
    return 1;
}

static int existsResource(lua_State* L) {
    ResourceKey key;
    if (!getResourceKey(L, resourceArgumentIndex(L), key)) {
        g_api->pushboolean(L, 0);
        return 1;
    }
    g_api->pushboolean(L, findRsrc(g_targetModule, key) != nullptr);
    return 1;
}

static int sizeResource(lua_State* L) {
    ResourceKey key;
    if (!getResourceKey(L, resourceArgumentIndex(L), key)) {
        g_api->pushnil(L);
        return 1;
    }
    HRSRC resource = findRsrc(g_targetModule, key);
    if (!resource) { g_api->pushnil(L); return 1; }
    g_api->pushinteger(L, static_cast<lua_Integer>(SizeofResource(g_targetModule, resource)));
    return 1;
}

struct ResourceNames {
    std::vector<std::wstring> names;
    std::vector<WORD> ids;
};

static BOOL CALLBACK enumResourceName(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR parameter) {
    auto* result = reinterpret_cast<ResourceNames*>(parameter);
    if (!result || !name) return TRUE;
    if (IS_INTRESOURCE(name)) result->ids.push_back(static_cast<WORD>(reinterpret_cast<ULONG_PTR>(name)));
    else result->names.emplace_back(name);
    return TRUE;
}

static bool isReservedRuntimeResource(WORD id) {
    return id == 31001 || id == 31002 || id == 31003;
}

static ResourceNames enumerateResources(HMODULE module, DWORD& error) {
    ResourceNames names;
    SetLastError(ERROR_SUCCESS);
    BOOL ok = EnumResourceNamesW(module, MAKEINTRESOURCEW(RT_RCDATA_ID),
                                 enumResourceName, reinterpret_cast<LONG_PTR>(&names));
    error = GetLastError();
    if (!ok && error != ERROR_RESOURCE_TYPE_NOT_FOUND && error != ERROR_RESOURCE_NAME_NOT_FOUND) {
        names.names.clear();
        names.ids.clear();
        return names;
    }
    std::sort(names.names.begin(), names.names.end());
    std::sort(names.ids.begin(), names.ids.end());
    return names;
}

static int listResources(lua_State* L) {
    // rsrc.list([includeRuntimeInternals]) and rsrc:list([includeRuntimeInternals]).
    const int optionIndex = (g_api->gettop(L) >= 1 && g_api->type(L, 1) == 5) ? 2 : 1;
    const bool includeInternal = g_api->gettop(L) >= optionIndex && g_api->toboolean(L, optionIndex);
    DWORD error = ERROR_SUCCESS;
    ResourceNames names = enumerateResources(g_targetModule, error);
    if (error != ERROR_SUCCESS && error != ERROR_RESOURCE_TYPE_NOT_FOUND &&
        error != ERROR_RESOURCE_NAME_NOT_FOUND) {
        g_api->pushnil(L);
        g_api->pushinteger(L, static_cast<lua_Integer>(error));
        return 2;
    }

    if (!includeInternal) {
        names.ids.erase(std::remove_if(names.ids.begin(), names.ids.end(), isReservedRuntimeResource), names.ids.end());
    }
    g_api->createtable(L, static_cast<int>(names.names.size() + names.ids.size()), 0);
    lua_Integer index = 1;
    for (const auto& name : names.names) {
        std::string utf8 = wideToUtf8(name.c_str());
        if (utf8.empty() && !name.empty()) continue;
        g_api->pushlstring(L, utf8.data(), utf8.size());
        g_api->rawseti(L, -2, index++);
    }
    for (WORD id : names.ids) {
        g_api->pushinteger(L, id);
        g_api->rawseti(L, -2, index++);
    }
    return 1;
}

static int countResources(lua_State* L) {
    const int optionIndex = (g_api->gettop(L) >= 1 && g_api->type(L, 1) == 5) ? 2 : 1;
    const bool includeInternal = g_api->gettop(L) >= optionIndex && g_api->toboolean(L, optionIndex);
    DWORD error = ERROR_SUCCESS;
    ResourceNames names = enumerateResources(g_targetModule, error);
    if (error != ERROR_SUCCESS && error != ERROR_RESOURCE_TYPE_NOT_FOUND &&
        error != ERROR_RESOURCE_NAME_NOT_FOUND) {
        g_api->pushnil(L);
        g_api->pushinteger(L, static_cast<lua_Integer>(error));
        return 2;
    }
    std::size_t count = names.names.size();
    for (WORD id : names.ids) {
        if (includeInternal || !isReservedRuntimeResource(id)) ++count;
    }
    g_api->pushinteger(L, static_cast<lua_Integer>(count));
    return 1;
}

static int modulePath(lua_State* L) {
    std::vector<wchar_t> buffer(32768, L'\0');
    DWORD length = GetModuleFileNameW(g_targetModule, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (!length || length >= buffer.size()) { g_api->pushnil(L); return 1; }
    std::string path = wideToUtf8(buffer.data(), static_cast<int>(length));
    g_api->pushlstring(L, path.data(), path.size());
    return 1;
}

static int readFromFile(lua_State* L) {
    // rsrc.readFile("path\\app.exe", "DATA") reads a named RT_RCDATA resource
    // from an arbitrary PE file. The returned Lua string owns a copy of bytes.
    const int base = (g_api->gettop(L) >= 3 && g_api->type(L, 1) == 5) ? 2 : 1;
    std::size_t pathLength = 0;
    const char* pathUtf8 = g_api->checklstring(L, base, &pathLength);
    std::wstring path = utf8ToWide(pathUtf8, pathLength);
    ResourceKey key;
    if (path.empty() || path.find(L'\0') != std::wstring::npos || !getResourceKey(L, base + 1, key)) {
        g_api->pushnil(L);
        return 1;
    }
    HMODULE image = LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!image) { g_api->pushnil(L); return 1; }
    bool found = pushResourceBytes(L, image, key);
    FreeLibrary(image);
    if (!found) g_api->pushnil(L);
    return 1;
}

static int readTextFromFile(lua_State* L) {
    const int base = (g_api->gettop(L) >= 3 && g_api->type(L, 1) == 5) ? 2 : 1;
    std::size_t pathLength = 0;
    const char* pathUtf8 = g_api->checklstring(L, base, &pathLength);
    std::wstring path = utf8ToWide(pathUtf8, pathLength);
    ResourceKey key;
    if (path.empty() || path.find(L'\0') != std::wstring::npos || !getResourceKey(L, base + 1, key)) {
        g_api->pushnil(L);
        g_api->pushstring(L, "invalid PE path or resource name/ID");
        return 2;
    }
    HMODULE image = LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!image) {
        g_api->pushnil(L);
        g_api->pushstring(L, "could not open PE image");
        return 2;
    }
    HRSRC resource = findRsrc(image, key);
    if (!resource) {
        FreeLibrary(image);
        g_api->pushnil(L);
        g_api->pushstring(L, "resource not found");
        return 2;
    }
    HGLOBAL loaded = LoadResource(image, resource);
    if (!loaded) {
        FreeLibrary(image);
        g_api->pushnil(L);
        g_api->pushstring(L, "LoadResource failed");
        return 2;
    }
    const char* bytes = static_cast<const char*>(LockResource(loaded));
    const DWORD size = SizeofResource(image, resource);
    const bool ok = pushUtf8Text(L, bytes, size);
    FreeLibrary(image);
    if (!ok) {
        g_api->pushnil(L);
        g_api->pushstring(L, "resource is not valid UTF-8 text");
        return 2;
    }
    return 1;
}

static int fileExists(lua_State* L) {
    const int base = (g_api->gettop(L) >= 3 && g_api->type(L, 1) == 5) ? 2 : 1;
    std::size_t pathLength = 0;
    const char* pathUtf8 = g_api->checklstring(L, base, &pathLength);
    std::wstring path = utf8ToWide(pathUtf8, pathLength);
    ResourceKey key;
    if (path.empty() || path.find(L'\0') != std::wstring::npos || !getResourceKey(L, base + 1, key)) {
        g_api->pushboolean(L, 0);
        return 1;
    }
    HMODULE image = LoadLibraryExW(path.c_str(), nullptr,
        LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!image) { g_api->pushboolean(L, 0); return 1; }
    bool exists = findRsrc(image, key) != nullptr;
    FreeLibrary(image);
    g_api->pushboolean(L, exists ? 1 : 0);
    return 1;
}

static int resourceType(lua_State* L) {
    (void)L;
    g_api->pushstring(L, "RCDATA");
    return 1;
}

static void addFunction(lua_State* L, const char* name, lua_CFunction function) {
    g_api->pushcclosure(L, function, 0);
    g_api->setfield(L, -2, name);
}

extern "C" __declspec(dllexport) int __cdecl luaopen_rsrc(lua_State* L) {
    g_api = findRuntimeApi(nullptr);
    if (!g_api) return 0;
    g_targetModule = findResourceOwner();
    if (!g_targetModule) return g_api->error(L, "rsrc: cannot identify the PE image containing Lua resources");

    g_api->createtable(L, 0, 16);
    addFunction(L, "read", readResource);
    addFunction(L, "readBytes", readResource);
    addFunction(L, "readText", readTextResource);
    addFunction(L, "require", requireResource);
    addFunction(L, "exists", existsResource);
    addFunction(L, "size", sizeResource);
    addFunction(L, "list", listResources);
    addFunction(L, "count", countResources);
    addFunction(L, "modulePath", modulePath);
    addFunction(L, "readFile", readFromFile);
    addFunction(L, "readTextFile", readTextFromFile);
    addFunction(L, "fileExists", fileExists);
    addFunction(L, "type", resourceType);

    // Make the table callable: rsrc("name") == rsrc.read("name").
    g_api->createtable(L, 0, 1);
    g_api->pushvalue(L, -2);
    g_api->setfield(L, -2, "__index");
    g_api->pushcclosure(L, readResource, 0);
    g_api->setfield(L, -2, "__call");
    g_api->setmetatable(L, -2);
    g_api->pushvalue(L, -1);
    g_api->setglobal(L, "rsrc");
    return 1;
}
