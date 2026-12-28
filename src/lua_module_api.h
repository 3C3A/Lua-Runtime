#pragma once
#ifndef LUA_MODULE_API_H
#define LUA_MODULE_API_H

#include <cstddef>
#include <cstdint>

static_assert(sizeof(void*) == 4, "Lua modules must be built for 32-bit x86");

struct lua_State;
typedef long long lua_Integer;
typedef int (__cdecl *lua_CFunction)(lua_State*);
typedef int (__cdecl *lua_KFunction)(lua_State*, int, std::intptr_t);
typedef int (__cdecl *luaL_loadbufferx_fn)(lua_State*, const char*, std::size_t, const char*, const char*);
typedef int (__cdecl *lua_gettop_fn)(lua_State*);
typedef int (__cdecl *lua_type_fn)(lua_State*, int);
typedef int (__cdecl *lua_toboolean_fn)(lua_State*, int);
typedef void (__cdecl *lua_pushnumber_fn)(lua_State*, double);
typedef void (__cdecl *lua_pushinteger_fn)(lua_State*, lua_Integer);
typedef void (__cdecl *lua_pushboolean_fn)(lua_State*, int);
typedef void (__cdecl *lua_pushnil_fn)(lua_State*);
typedef const char* (__cdecl *lua_pushlstring_fn)(lua_State*, const char*, std::size_t);
typedef void (__cdecl *lua_pushcclosure_fn)(lua_State*, lua_CFunction, int);
typedef void (__cdecl *lua_pushvalue_fn)(lua_State*, int);
typedef void (__cdecl *lua_pushlightuserdata_fn)(lua_State*, void*);
typedef void (__cdecl *lua_setfield_fn)(lua_State*, int, const char*);
typedef int (__cdecl *lua_getfield_fn)(lua_State*, int, const char*);
typedef int (__cdecl *lua_getglobal_fn)(lua_State*, const char*);
typedef int (__cdecl *lua_setmetatable_fn)(lua_State*, int);
typedef int (__cdecl *lua_rawgeti_fn)(lua_State*, int, lua_Integer);
typedef void (__cdecl *lua_rawseti_fn)(lua_State*, int, lua_Integer);
typedef void* (__cdecl *lua_touserdata_fn)(lua_State*, int);
typedef double (__cdecl *luaL_checknumber_fn)(lua_State*, int);
typedef const char* (__cdecl *luaL_checklstring_fn)(lua_State*, int, std::size_t*);
typedef int (__cdecl *luaL_error_fn)(lua_State*, const char*, ...);
typedef int (__cdecl *luaL_ref_fn)(lua_State*, int);
typedef void (__cdecl *luaL_unref_fn)(lua_State*, int, int);
typedef double (__cdecl *lua_tonumberx_fn)(lua_State*, int, int*);
typedef lua_State* (__cdecl *luaL_newstate_fn)(void);
typedef void (__cdecl *lua_close_fn)(lua_State*);
typedef void (__cdecl *luaL_requiref_fn)(lua_State*, const char*, lua_CFunction, int);
typedef int (__cdecl *lua_pcallk_fn)(lua_State*, int, int, int, std::intptr_t, lua_KFunction);
typedef const char* (__cdecl *lua_tolstring_fn)(lua_State*, int, std::size_t*);
typedef void (__cdecl *lua_settop_fn)(lua_State*, int);
typedef void (__cdecl *lua_createtable_fn)(lua_State*, int, int);
typedef void (__cdecl *lua_setglobal_fn)(lua_State*, const char*);
typedef const char* (__cdecl *lua_pushstring_fn)(lua_State*, const char*);
typedef int (__cdecl *luaopen_fn)(lua_State*);

struct LuaApi {
    luaL_loadbufferx_fn loadbufferx = nullptr;
    lua_gettop_fn gettop = nullptr;
    lua_type_fn type = nullptr;
    lua_toboolean_fn toboolean = nullptr;
    lua_pushnumber_fn pushnumber = nullptr;
    lua_pushinteger_fn pushinteger = nullptr;
    lua_pushboolean_fn pushboolean = nullptr;
    lua_pushnil_fn pushnil = nullptr;
    lua_pushlstring_fn pushlstring = nullptr;
    lua_pushcclosure_fn pushcclosure = nullptr;
    lua_pushvalue_fn pushvalue = nullptr;
    lua_pushlightuserdata_fn pushlightuserdata = nullptr;
    lua_setfield_fn setfield = nullptr;
    lua_getfield_fn getfield = nullptr;
    lua_getglobal_fn getglobal = nullptr;
    lua_setmetatable_fn setmetatable = nullptr;
    lua_rawgeti_fn rawgeti = nullptr;
    lua_touserdata_fn touserdata = nullptr;
    luaL_checknumber_fn checknumber = nullptr;
    luaL_checklstring_fn checklstring = nullptr;
    luaL_error_fn error = nullptr;
    luaL_ref_fn ref = nullptr;
    luaL_unref_fn unref = nullptr;
    lua_tonumberx_fn tonumberx = nullptr;
    luaL_newstate_fn newstate = nullptr;
    lua_close_fn close = nullptr;
    luaL_requiref_fn requiref = nullptr;
    lua_pcallk_fn pcallk = nullptr;
    lua_tolstring_fn tolstring = nullptr;
    lua_settop_fn settop = nullptr;
    lua_createtable_fn createtable = nullptr;
    lua_pushstring_fn pushstring = nullptr;
    lua_rawseti_fn rawseti = nullptr;
    lua_setglobal_fn setglobal = nullptr;
    luaopen_fn open_base = nullptr;
    luaopen_fn open_coroutine = nullptr;
    luaopen_fn open_table = nullptr;
    luaopen_fn open_io = nullptr;
    luaopen_fn open_os = nullptr;
    luaopen_fn open_string = nullptr;
    luaopen_fn open_math = nullptr;
    luaopen_fn open_utf8 = nullptr;
    luaopen_fn open_package = nullptr;
    luaopen_fn open_debug = nullptr;
};

using LuaRuntimeGetApiFn = const LuaApi* (__cdecl*)();
static constexpr int LUA_MODULE_REGISTRYINDEX = -1073742823;
static constexpr int LUA_MODULE_TFUNCTION = 6;

extern "C" {
    lua_State* __cdecl luaL_newstate(void);
    void __cdecl lua_close(lua_State*);
    int __cdecl luaL_loadbufferx(lua_State*, const char*, std::size_t, const char*, const char*);
    void __cdecl luaL_requiref(lua_State*, const char*, lua_CFunction, int);
    int __cdecl lua_pcallk(lua_State*, int, int, int, std::intptr_t, lua_KFunction);
    const char* __cdecl lua_tolstring(lua_State*, int, std::size_t*);
    void __cdecl lua_settop(lua_State*, int);
    void __cdecl lua_createtable(lua_State*, int, int);
    const char* __cdecl lua_pushstring(lua_State*, const char*);
    void __cdecl lua_setglobal(lua_State*, const char*);
    int __cdecl lua_gettop(lua_State*);
    int __cdecl lua_type(lua_State*, int);
    int __cdecl lua_toboolean(lua_State*, int);
    void __cdecl lua_pushnumber(lua_State*, double);
    void __cdecl lua_pushinteger(lua_State*, lua_Integer);
    void __cdecl lua_pushboolean(lua_State*, int);
    void __cdecl lua_pushnil(lua_State*);
    const char* __cdecl lua_pushlstring(lua_State*, const char*, std::size_t);
    void __cdecl lua_pushcclosure(lua_State*, lua_CFunction, int);
    void __cdecl lua_pushvalue(lua_State*, int);
    void __cdecl lua_pushlightuserdata(lua_State*, void*);
    void __cdecl lua_setfield(lua_State*, int, const char*);
    int __cdecl lua_getfield(lua_State*, int, const char*);
    int __cdecl lua_getglobal(lua_State*, const char*);
    int __cdecl lua_setmetatable(lua_State*, int);
    int __cdecl lua_rawgeti(lua_State*, int, lua_Integer);
    void __cdecl lua_rawseti(lua_State*, int, lua_Integer);
    void* __cdecl lua_touserdata(lua_State*, int);
    double __cdecl luaL_checknumber(lua_State*, int);
    const char* __cdecl luaL_checklstring(lua_State*, int, std::size_t*);
    int __cdecl luaL_error(lua_State*, const char*, ...);
    int __cdecl luaL_ref(lua_State*, int);
    void __cdecl luaL_unref(lua_State*, int, int);
    double __cdecl lua_tonumberx(lua_State*, int, int*);
    int __cdecl luaopen_base(lua_State*);
    int __cdecl luaopen_coroutine(lua_State*);
    int __cdecl luaopen_table(lua_State*);
    int __cdecl luaopen_io(lua_State*);
    int __cdecl luaopen_os(lua_State*);
    int __cdecl luaopen_string(lua_State*);
    int __cdecl luaopen_math(lua_State*);
    int __cdecl luaopen_utf8(lua_State*);
    int __cdecl luaopen_package(lua_State*);
    int __cdecl luaopen_debug(lua_State*);
}

#endif
