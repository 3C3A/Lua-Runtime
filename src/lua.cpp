#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <cstdint>
#include <array>
#include <algorithm>
#include <cwctype>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "lua_module_api.h"

namespace fs = std::filesystem;

static_assert(sizeof(void*) == 4, "Lua Runtime must be built with a 32-bit x86 MinGW compiler (lua.dll is PE32/i386).");

// Lua 5.5.1 embedded-resource IDs. Keep these stable for debin compatibility.
static constexpr WORD RES_SCRIPT_ID = 31001;
static constexpr WORD RES_LUADLL_ID = 31002;
static constexpr WORD RES_PACK_ID   = 31003;
static constexpr DWORD RES_LANG     = 0x0409; // English (United States)
static constexpr char PACK_MAGIC[8] = {'L','R','S','R','C','0','1','\0'};
static constexpr std::uint32_t PACK_VERSION = 1;

static std::wstring winError(DWORD code = GetLastError()) {
    wchar_t* buffer = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                             FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, code, 0, reinterpret_cast<wchar_t*>(&buffer), 0, nullptr);
    std::wstring result = (n && buffer) ? std::wstring(buffer, n) : L"Windows 오류 " + std::to_wstring(code);
    if (buffer) LocalFree(buffer);
    while (!result.empty() && (result.back() == L'\r' || result.back() == L'\n' || result.back() == L' ')) result.pop_back();
    return result;
}

// Write UTF-16 directly to a Windows console. Wide iostreams under the
// default "C" locale can stop at the first non-ASCII character (for example,
// Korean text), which previously reduced the help screen to "Lua Runtime".
// When stdout/stderr is redirected, emit UTF-8 instead.
static void writeWideHandle(HANDLE handle, const std::wstring& text) {
    if (!handle || handle == INVALID_HANDLE_VALUE || text.empty()) return;
    DWORD consoleMode = 0;
    if (GetConsoleMode(handle, &consoleMode)) {
        std::size_t offset = 0;
        while (offset < text.size()) {
            DWORD chunk = (DWORD)std::min<std::size_t>(text.size() - offset, 30000);
            DWORD written = 0;
            if (!WriteConsoleW(handle, text.data() + offset, chunk, &written, nullptr) || written == 0) return;
            offset += written;
        }
        return;
    }
    if (text.size() > (std::size_t)std::numeric_limits<int>::max()) return;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) return;
    std::string utf8((std::size_t)bytes, '\0');
    if (!WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), utf8.data(), bytes, nullptr, nullptr)) return;
    std::size_t offset = 0;
    while (offset < utf8.size()) {
        DWORD chunk = (DWORD)std::min<std::size_t>(utf8.size() - offset, 1u << 20);
        DWORD written = 0;
        if (!WriteFile(handle, utf8.data() + offset, chunk, &written, nullptr) || written == 0) return;
        offset += written;
    }
}
static void writeWideOut(const std::wstring& text) { writeWideHandle(GetStdHandle(STD_OUTPUT_HANDLE), text); }
static void writeWideErr(const std::wstring& text) { writeWideHandle(GetStdHandle(STD_ERROR_HANDLE), text); }

// Lua API errors are UTF-8 byte strings. Convert them to UTF-16 before writing
// to a console; redirected output is converted back to UTF-8 by writeWideHandle.
// Invalid UTF-8 bytes are replaced rather than corrupting the rest of the message.
static void writeUtf8Handle(HANDLE handle, const std::string& text) {
    if (text.empty()) return;
    if (text.size() > (std::size_t)std::numeric_limits<int>::max()) {
        writeWideHandle(handle, L"[메시지가 너무 커서 출력할 수 없습니다.]\n");
        return;
    }
    const int inputLength = (int)text.size();
    int wideLength = MultiByteToWideChar(CP_UTF8, 0, text.data(), inputLength, nullptr, 0);
    if (wideLength <= 0) {
        writeWideHandle(handle, L"[UTF-8 메시지를 변환하지 못했습니다.]\n");
        return;
    }
    std::wstring wide((std::size_t)wideLength, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, 0, text.data(), inputLength, wide.data(), wideLength)) {
        writeWideHandle(handle, L"[UTF-8 메시지를 변환하지 못했습니다.]\n");
        return;
    }
    writeWideHandle(handle, wide);
}
static void writeUtf8Err(const std::string& text) { writeUtf8Handle(GetStdHandle(STD_ERROR_HANDLE), text); }

// Runtime-generated messages use one format. Lua print() remains untouched:
// script output is user data and must not receive runtime prefixes.
static void writeError(const std::wstring& message) {
    writeWideErr(L"[오류] " + message + L"\n");
}
static void writeSuccess(const std::wstring& message) {
    writeWideOut(L"[완료] " + message + L"\n");
}
static void configureConsoleEncoding() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
}
static void initializeConsoleStreams() {
    configureConsoleEncoding();
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
}

static std::string wideToUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), (int)value.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((std::size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), (int)value.size(), out.data(), n, nullptr, nullptr);
    return out;
}

static std::wstring utf8ToWide(const std::string& value) {
    if (value.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), (int)value.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out((std::size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), (int)value.size(), out.data(), n);
    return out;
}

static bool readFile(const fs::path& path, std::vector<std::uint8_t>& data, std::wstring& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { error = L"파일을 열 수 없습니다: " + path.wstring(); return false; }
    f.seekg(0, std::ios::end);
    std::streamoff size = f.tellg();
    if (size < 0 || (std::uint64_t)size > (std::uint64_t)std::numeric_limits<std::size_t>::max()) {
        error = L"파일 크기가 올바르지 않습니다: " + path.wstring(); return false;
    }
    f.seekg(0, std::ios::beg);
    data.resize((std::size_t)size);
    if (size && !f.read(reinterpret_cast<char*>(data.data()), size)) {
        error = L"파일을 끝까지 읽지 못했습니다: " + path.wstring(); return false;
    }
    return true;
}

static bool writeFile(const fs::path& path, const std::vector<std::uint8_t>& data, std::wstring& error) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { error = L"파일을 만들 수 없습니다: " + path.wstring(); return false; }
    if (!data.empty()) f.write(reinterpret_cast<const char*>(data.data()), (std::streamsize)data.size());
    if (!f) { error = L"파일을 기록하지 못했습니다: " + path.wstring(); return false; }
    return true;
}

static fs::path modulePath(HMODULE module) {
    std::vector<wchar_t> buffer(32768);
    DWORD n = GetModuleFileNameW(module, buffer.data(), (DWORD)buffer.size());
    if (!n || n >= buffer.size()) return {};
    return fs::path(std::wstring(buffer.data(), n));
}

[[maybe_unused]] static fs::path currentRuntimePath() {
    return modulePath(GetModuleHandleW(nullptr));
}

static std::wstring widePath(const fs::path& p) { return p.wstring(); }

[[maybe_unused]] static fs::path defaultOutput(const fs::path& input, const wchar_t* extension) {
    fs::path p = input;
    p.replace_extension(extension);
    return p;
}

static std::uint32_t crc32(const std::uint8_t* p, std::size_t n) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static void putU16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back((std::uint8_t)(v & 0xFF)); out.push_back((std::uint8_t)(v >> 8));
}
static void putU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back((std::uint8_t)(v >> (i * 8)));
}
static void putU64(std::vector<std::uint8_t>& out, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) out.push_back((std::uint8_t)(v >> (i * 8)));
}
static bool getU32(const std::vector<std::uint8_t>& b, std::size_t& p, std::uint32_t& v) {
    if (p > b.size() || b.size() - p < 4) return false;
    v = 0; for (int i = 0; i < 4; ++i) v |= (std::uint32_t)b[p + i] << (i * 8); p += 4; return true;
}
static bool getU64(const std::vector<std::uint8_t>& b, std::size_t& p, std::uint64_t& v) {
    if (p > b.size() || b.size() - p < 8) return false;
    v = 0; for (int i = 0; i < 8; ++i) v |= (std::uint64_t)b[p + i] << (i * 8); p += 8; return true;
}

// A small dependency-free JSON reader. It supports objects, arrays, strings,
// numbers, booleans, null, UTF-8 escapes and surrogate pairs.
struct Json {
    enum class Kind { Null, Bool, Number, String, Array, Object } kind = Kind::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Json> array;
    std::map<std::string, Json> object;
};

class JsonParser {
    const std::string& s;
    std::size_t p = 0;
    std::string error;
    void ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) ++p; }
    bool fail(const char* message) { error = message; return false; }
    static void appendUtf8(std::string& out, std::uint32_t cp) {
        if (cp <= 0x7F) out.push_back((char)cp);
        else if (cp <= 0x7FF) { out.push_back((char)(0xC0 | (cp >> 6))); out.push_back((char)(0x80 | (cp & 0x3F))); }
        else if (cp <= 0xFFFF) { out.push_back((char)(0xE0 | (cp >> 12))); out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); out.push_back((char)(0x80 | (cp & 0x3F))); }
        else { out.push_back((char)(0xF0 | (cp >> 18))); out.push_back((char)(0x80 | ((cp >> 12) & 0x3F))); out.push_back((char)(0x80 | ((cp >> 6) & 0x3F))); out.push_back((char)(0x80 | (cp & 0x3F))); }
    }
    bool hex4(std::uint32_t& v) {
        if (p + 4 > s.size()) return false;
        v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[p++]; v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool parseString(std::string& out) {
        if (p >= s.size() || s[p++] != '"') return fail("문자열 시작 따옴표가 없습니다.");
        out.clear();
        while (p < s.size()) {
            unsigned char c = (unsigned char)s[p++];
            if (c == '"') return true;
            if (c < 0x20) return fail("JSON 문자열에 제어 문자가 있습니다.");
            if (c != '\\') { out.push_back((char)c); continue; }
            if (p >= s.size()) return fail("JSON 이스케이프가 잘렸습니다.");
            char e = s[p++];
            switch (e) {
                case '"': out.push_back('"'); break; case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break; case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break; case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break; case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!hex4(cp)) return fail("잘못된 \\u 이스케이프입니다.");
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (p + 2 > s.size() || s[p] != '\\' || s[p + 1] != 'u') return fail("잘못된 UTF-16 surrogate pair입니다.");
                        p += 2; std::uint32_t low = 0;
                        if (!hex4(low) || low < 0xDC00 || low > 0xDFFF) return fail("잘못된 UTF-16 surrogate pair입니다.");
                        cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) return fail("짝이 없는 UTF-16 low surrogate입니다.");
                    appendUtf8(out, cp); break;
                }
                default: return fail("알 수 없는 JSON 이스케이프입니다.");
            }
        }
        return fail("JSON 문자열이 닫히지 않았습니다.");
    }
    bool parseValue(Json& out, int depth) {
        if (depth > 128) return fail("JSON 중첩 깊이가 너무 깊습니다.");
        ws(); if (p >= s.size()) return fail("JSON 값이 없습니다.");
        char c = s[p];
        if (c == '"') { out.kind = Json::Kind::String; return parseString(out.string); }
        if (c == '{') {
            ++p; out.kind = Json::Kind::Object; ws();
            if (p < s.size() && s[p] == '}') { ++p; return true; }
            for (;;) {
                ws(); std::string key;
                if (!parseString(key)) return false;
                ws(); if (p >= s.size() || s[p++] != ':') return fail("JSON 객체에서 ':'가 필요합니다.");
                Json value; if (!parseValue(value, depth + 1)) return false;
                out.object[key] = std::move(value); ws();
                if (p >= s.size()) return fail("JSON 객체가 닫히지 않았습니다.");
                char sep = s[p++]; if (sep == '}') return true; if (sep != ',') return fail("JSON 객체에서 ',' 또는 '}'가 필요합니다.");
            }
        }
        if (c == '[') {
            ++p; out.kind = Json::Kind::Array; ws();
            if (p < s.size() && s[p] == ']') { ++p; return true; }
            for (;;) {
                Json value; if (!parseValue(value, depth + 1)) return false;
                out.array.push_back(std::move(value)); ws();
                if (p >= s.size()) return fail("JSON 배열이 닫히지 않았습니다.");
                char sep = s[p++]; if (sep == ']') return true; if (sep != ',') return fail("JSON 배열에서 ',' 또는 ']'가 필요합니다.");
            }
        }
        if (s.compare(p, 4, "true") == 0) { p += 4; out.kind = Json::Kind::Bool; out.boolean = true; return true; }
        if (s.compare(p, 5, "false") == 0) { p += 5; out.kind = Json::Kind::Bool; out.boolean = false; return true; }
        if (s.compare(p, 4, "null") == 0) { p += 4; out.kind = Json::Kind::Null; return true; }
        std::size_t start = p;
        if (s[p] == '-') ++p;
        while (p < s.size() && s[p] >= '0' && s[p] <= '9') ++p;
        if (p < s.size() && s[p] == '.') { ++p; while (p < s.size() && s[p] >= '0' && s[p] <= '9') ++p; }
        if (p < s.size() && (s[p] == 'e' || s[p] == 'E')) { ++p; if (p < s.size() && (s[p] == '+' || s[p] == '-')) ++p; while (p < s.size() && s[p] >= '0' && s[p] <= '9') ++p; }
        if (p == start) return fail("올바르지 않은 JSON 값입니다.");
        out.kind = Json::Kind::Number;
        try { out.number = std::stod(s.substr(start, p - start)); } catch (...) { return fail("JSON 숫자가 올바르지 않습니다."); }
        return true;
    }
public:
    explicit JsonParser(const std::string& text) : s(text) {}
    bool parse(Json& out, std::string& why) {
        if (!parseValue(out, 0)) { why = error + " 위치 " + std::to_string(p); return false; }
        ws(); if (p != s.size()) { why = "JSON 뒤에 불필요한 문자가 있습니다. 위치 " + std::to_string(p); return false; }
        return true;
    }
};

static const Json* member(const Json& j, const char* key) {
    if (j.kind != Json::Kind::Object) return nullptr;
    auto it = j.object.find(key); return it == j.object.end() ? nullptr : &it->second;
}
static std::string getString(const Json& j, const char* key, const std::string& fallback = {}) {
    const Json* v = member(j, key);
    return v && v->kind == Json::Kind::String ? v->string : fallback;
}

struct PackEntry {
    std::uint32_t type = 1; // 1=file, 2=icon, 3=manifest, 4=version JSON
    std::string name;
    std::vector<std::uint8_t> data;
};

static bool writePack(const std::vector<PackEntry>& entries, const fs::path& output, std::wstring& error) {
    std::vector<std::uint8_t> b;
    b.insert(b.end(), PACK_MAGIC, PACK_MAGIC + 8); putU32(b, PACK_VERSION); putU32(b, (std::uint32_t)entries.size());
    for (const auto& e : entries) {
        if (e.name.size() > 65535) { error = L"리소스 이름이 너무 깁니다."; return false; }
        putU32(b, e.type); putU32(b, (std::uint32_t)e.name.size()); putU64(b, (std::uint64_t)e.data.size());
        putU32(b, crc32(e.data.data(), e.data.size()));
        b.insert(b.end(), e.name.begin(), e.name.end()); b.insert(b.end(), e.data.begin(), e.data.end());
    }
    return writeFile(output, b, error);
}

static bool readPack(const fs::path& path, std::vector<PackEntry>& entries, std::wstring& error) {
    std::vector<std::uint8_t> b;
    if (!readFile(path, b, error)) return false;
    if (b.size() < 16 || std::memcmp(b.data(), PACK_MAGIC, 8) != 0) { error = L"올바른 Lua .rsrc 파일이 아닙니다."; return false; }
    std::size_t p = 8; std::uint32_t version = 0, count = 0;
    if (!getU32(b, p, version) || !getU32(b, p, count) || version != PACK_VERSION || count > 100000) {
        error = L"지원하지 않거나 손상된 .rsrc 헤더입니다."; return false;
    }
    entries.clear(); entries.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        PackEntry e; std::uint32_t nameLen = 0, crc = 0; std::uint64_t dataLen = 0;
        if (!getU32(b, p, e.type) || !getU32(b, p, nameLen) || !getU64(b, p, dataLen) || !getU32(b, p, crc) ||
            nameLen > b.size() - p) { error = L".rsrc 항목 헤더가 손상되었습니다."; return false; }
        e.name.assign(reinterpret_cast<const char*>(b.data() + p), nameLen); p += nameLen;
        if (dataLen > b.size() - p) { error = L".rsrc 항목 데이터가 잘렸습니다."; return false; }
        e.data.assign(b.begin() + (std::ptrdiff_t)p, b.begin() + (std::ptrdiff_t)(p + (std::size_t)dataLen)); p += (std::size_t)dataLen;
        if (crc32(e.data.data(), e.data.size()) != crc) { error = L".rsrc 항목 CRC32가 일치하지 않습니다: " + utf8ToWide(e.name); return false; }
        entries.push_back(std::move(e));
    }
    if (p != b.size()) { error = L".rsrc 파일 끝에 알 수 없는 데이터가 있습니다."; return false; }
    return true;
}

[[maybe_unused]] static bool makeResourcePack(const fs::path& manifestPath, const fs::path& outputPath, std::wstring& error) {
    std::vector<std::uint8_t> jsonBytes;
    if (!readFile(manifestPath, jsonBytes, error)) return false;
    std::string jsonText(jsonBytes.begin(), jsonBytes.end());
    if (jsonText.size() >= 3 && (unsigned char)jsonText[0] == 0xEF && (unsigned char)jsonText[1] == 0xBB && (unsigned char)jsonText[2] == 0xBF)
        jsonText.erase(0, 3);
    Json root; std::string parseError;
    JsonParser parser(jsonText);
    if (!parser.parse(root, parseError) || root.kind != Json::Kind::Object) {
        error = L"JSON 리소스 설명 파일을 해석하지 못했습니다: " + utf8ToWide(parseError); return false;
    }
    const fs::path base = manifestPath.parent_path();
    std::vector<PackEntry> entries;
    const Json* version = member(root, "version");
    if (version && version->kind == Json::Kind::Object) {
        std::string vtext;
        // Store only the version object as compact JSON-like metadata for future runtime APIs.
        // Native VERSIONINFO fields are built from the parsed object during enbin/dll.
        for (const auto& kv : version->object) {
            if (!vtext.empty()) vtext += '\n';
            vtext += kv.first; vtext += '=';
            if (kv.second.kind == Json::Kind::String) vtext += kv.second.string;
            else if (kv.second.kind == Json::Kind::Number) vtext += std::to_string(kv.second.number);
            else if (kv.second.kind == Json::Kind::Bool) vtext += kv.second.boolean ? "true" : "false";
        }
        PackEntry e; e.type = 4; e.name = "__version__"; e.data.assign(vtext.begin(), vtext.end()); entries.push_back(std::move(e));
    }
    auto addSinglePath = [&](const char* key, std::uint32_t type, const char* internalName) -> bool {
        const Json* v = member(root, key);
        if (!v) return true;
        if (v->kind != Json::Kind::String) { error = L"JSON의 '" + utf8ToWide(key) + L"' 값은 파일 경로 문자열이어야 합니다."; return false; }
        fs::path p = fs::u8path(v->string);
        if (p.is_relative()) p = base / p;
        PackEntry e; e.type = type; e.name = internalName;
        if (!readFile(p, e.data, error)) return false;
        entries.push_back(std::move(e)); return true;
    };
    if (!addSinglePath("icon", 2, "__icon__")) return false;
    if (!addSinglePath("manifest", 3, "__manifest__")) return false;

    const Json* files = member(root, "files");
    if (files) {
        if (files->kind == Json::Kind::Array) {
            for (const Json& item : files->array) {
                if (item.kind != Json::Kind::Object) { error = L"files 배열의 각 항목은 객체여야 합니다."; return false; }
                std::string name = getString(item, "name");
                std::string path = getString(item, "path");
                if (name.empty() || path.empty()) { error = L"files 항목에는 name과 path가 모두 필요합니다."; return false; }
                fs::path p = fs::u8path(path); if (p.is_relative()) p = base / p;
                PackEntry e; e.type = 1; e.name = name;
                if (!readFile(p, e.data, error)) return false;
                entries.push_back(std::move(e));
            }
        } else if (files->kind == Json::Kind::Object) {
            for (const auto& kv : files->object) {
                std::string path;
                if (kv.second.kind == Json::Kind::String) path = kv.second.string;
                else if (kv.second.kind == Json::Kind::Object) path = getString(kv.second, "path");
                if (path.empty()) { error = L"files 객체의 각 값은 경로 문자열 또는 {path: ...}여야 합니다."; return false; }
                fs::path p = fs::u8path(path); if (p.is_relative()) p = base / p;
                PackEntry e; e.type = 1; e.name = kv.first;
                if (!readFile(p, e.data, error)) return false;
                entries.push_back(std::move(e));
            }
        } else { error = L"JSON의 files는 배열 또는 객체여야 합니다."; return false; }
    }
    return writePack(entries, outputPath, error);
}

static std::uint16_t readLE16(const std::vector<std::uint8_t>& b, std::size_t p) {
    return (std::uint16_t)b[p] | ((std::uint16_t)b[p + 1] << 8);
}
static std::uint32_t readLE32(const std::vector<std::uint8_t>& b, std::size_t p) {
    return (std::uint32_t)b[p] | ((std::uint32_t)b[p + 1] << 8) | ((std::uint32_t)b[p + 2] << 16) | ((std::uint32_t)b[p + 3] << 24);
}

static std::vector<std::uint8_t> makeVersionBlock(const Json* version, bool isDll) {
    Json empty; const Json& v = version ? *version : empty;
    auto get = [&](const char* upper, const char* lower, const char* fallback = "") {
        std::string s1 = getString(v, upper, ""); return s1.empty() ? getString(v, lower, fallback) : s1;
    };
    auto versionParts = [&](const std::string& s) {
        std::uint16_t a[4] = {1,0,0,0};
        unsigned x[4] = {1,0,0,0};
        std::size_t pos = 0;
        for (int i = 0; i < 4 && pos < s.size(); ++i) {
            std::size_t end = s.find('.', pos); if (end == std::string::npos) end = s.size();
            try { x[i] = (unsigned)std::stoul(s.substr(pos, end - pos)); } catch (...) { x[i] = (i == 0 ? 1u : 0u); }
            x[i] = std::min(x[i], 65535u); pos = end + 1;
        }
        for (int i = 0; i < 4; ++i) a[i] = (std::uint16_t)x[i];
        return std::array<std::uint16_t,4>{a[0],a[1],a[2],a[3]};
    };
    std::string fv = get("FileVersion", "fileVersion", "1.0.0.0");
    std::string pv = get("ProductVersion", "productVersion", fv.c_str());
    auto f = versionParts(fv), p = versionParts(pv);
    std::vector<std::uint8_t> fixed;
    putU32(fixed, 0xFEEF04BDu); putU32(fixed, 0x00010000u);
    putU32(fixed, ((std::uint32_t)f[0] << 16) | f[1]); putU32(fixed, ((std::uint32_t)f[2] << 16) | f[3]);
    putU32(fixed, ((std::uint32_t)p[0] << 16) | p[1]); putU32(fixed, ((std::uint32_t)p[2] << 16) | p[3]);
    putU32(fixed, 0x0000003Fu); putU32(fixed, 0);
    putU32(fixed, 0x00040004u); putU32(fixed, isDll ? 0x00000002u : 0x00000001u);
    putU32(fixed, 0); putU32(fixed, 0); putU32(fixed, 0);

    auto appendWord = [](std::vector<std::uint8_t>& b, std::uint16_t x) { putU16(b, x); };
    auto align4 = [](std::vector<std::uint8_t>& b) { while (b.size() & 3u) b.push_back(0); };
    auto makeBlock = [&](const std::wstring& key, std::uint16_t type, std::uint16_t valueLength,
                         const std::vector<std::uint8_t>& value, const std::vector<std::vector<std::uint8_t>>& children) {
        std::vector<std::uint8_t> b; appendWord(b, 0); appendWord(b, valueLength); appendWord(b, type);
        for (wchar_t c : key) appendWord(b, (std::uint16_t)c);
        appendWord(b, 0); align4(b);
        b.insert(b.end(), value.begin(), value.end());
        if (!children.empty()) align4(b);
        for (const auto& child : children) { b.insert(b.end(), child.begin(), child.end()); if (&child != &children.back()) align4(b); }
        if (b.size() > 65535) return std::vector<std::uint8_t>{};
        std::uint16_t len = (std::uint16_t)b.size(); b[0] = (std::uint8_t)len; b[1] = (std::uint8_t)(len >> 8); return b;
    };
    auto makeString = [&](const wchar_t* key, const std::string& utf8) {
        std::wstring w = utf8ToWide(utf8); if (w.empty() && !utf8.empty()) w = L"?";
        std::vector<std::uint8_t> value; for (wchar_t c : w) putU16(value, (std::uint16_t)c); putU16(value, 0);
        return makeBlock(key, 1, (std::uint16_t)(w.size() + 1), value, {});
    };
    std::vector<std::vector<std::uint8_t>> stringBlocks;
    const std::pair<const wchar_t*, std::string> strings[] = {
        {L"CompanyName", get("CompanyName", "companyName")},
        {L"FileDescription", get("FileDescription", "fileDescription", "Lua application")},
        {L"FileVersion", fv},
        {L"InternalName", get("InternalName", "internalName")},
        {L"LegalCopyright", get("LegalCopyright", "legalCopyright")},
        {L"OriginalFilename", get("OriginalFilename", "originalFilename")},
        {L"ProductName", get("ProductName", "productName", "Lua Runtime Application")},
        {L"ProductVersion", pv},
        {L"Comments", get("Comments", "comments")}
    };
    for (const auto& item : strings) if (!item.second.empty()) stringBlocks.push_back(makeString(item.first, item.second));
    auto table = makeBlock(L"040904B0", 1, 0, {}, stringBlocks);
    std::vector<std::vector<std::uint8_t>> sfiChildren; if (!table.empty()) sfiChildren.push_back(table);
    auto sfi = makeBlock(L"StringFileInfo", 1, 0, {}, sfiChildren);
    std::vector<std::uint8_t> translation; putU16(translation, 0x0409); putU16(translation, 1200);
    auto var = makeBlock(L"Translation", 0, 4, translation, {});
    std::vector<std::vector<std::uint8_t>> vfiChildren; vfiChildren.push_back(var);
    auto vfi = makeBlock(L"VarFileInfo", 1, 0, {}, vfiChildren);
    std::vector<std::vector<std::uint8_t>> children;
    if (!sfi.empty()) children.push_back(sfi);
    if (!vfi.empty()) children.push_back(vfi);
    return makeBlock(L"VS_VERSION_INFO", 0, (std::uint16_t)fixed.size(), fixed, children);
}

static bool addIconResources(HANDLE update, const std::vector<std::uint8_t>& ico, std::wstring& error) {
    if (ico.size() < 6 || readLE16(ico, 0) != 0 || readLE16(ico, 2) != 1) { error = L"icon 파일이 올바른 Windows .ico 형식이 아닙니다."; return false; }
    std::uint16_t count = readLE16(ico, 4);
    if (!count || count > 1024 || ico.size() < 6u + (std::size_t)count * 16u) { error = L"ICO 이미지 목록이 손상되었습니다."; return false; }
    std::vector<std::uint8_t> group; putU16(group, 0); putU16(group, 1); putU16(group, count);
    for (std::uint16_t i = 0; i < count; ++i) {
        std::size_t ep = 6u + (std::size_t)i * 16u;
        std::uint32_t bytes = readLE32(ico, ep + 8); std::uint32_t offset = readLE32(ico, ep + 12);
        if ((std::uint64_t)offset + bytes > ico.size() || bytes == 0) { error = L"ICO 이미지 데이터 범위가 잘못되었습니다."; return false; }
        std::uint16_t id = (std::uint16_t)(i + 1);
        if (!UpdateResourceW(update, MAKEINTRESOURCEW(3), MAKEINTRESOURCEW(id), (WORD)RES_LANG,
                             const_cast<std::uint8_t*>(ico.data() + offset), bytes)) {
            error = L"ICO 이미지 리소스를 추가하지 못했습니다: " + winError(); return false;
        }
        // GRPICONDIRENTRY is 14 bytes: the first four bytes of
        // ICONDIRENTRY, followed by planes, bit count, image size and ID.
        // Do NOT copy ICO bytes 4..7 here: those fields are appended below.
        group.push_back(ico[ep]); group.push_back(ico[ep + 1]);
        group.push_back(ico[ep + 2]); group.push_back(ico[ep + 3]);
        putU16(group, readLE16(ico, ep + 4)); // planes
        putU16(group, readLE16(ico, ep + 6)); // bit count
        putU32(group, bytes); putU16(group, id);
    }
    if (group.size() != 6u + (std::size_t)count * 14u) {
        error = L"그룹 아이콘 데이터 크기가 올바르지 않습니다.";
        return false;
    }
    if (!UpdateResourceW(update, MAKEINTRESOURCEW(14), MAKEINTRESOURCEW(1), (WORD)RES_LANG,
                         group.data(), (DWORD)group.size())) {
        error = L"그룹 아이콘 리소스를 추가하지 못했습니다: " + winError(); return false;
    }
    return true;
}

static bool embedPackageResources(HANDLE update, const std::vector<PackEntry>& entries, bool isDll, std::wstring& error) {
    const Json* versionJson = nullptr;
    Json versionObject; versionObject.kind = Json::Kind::Object;
    std::vector<std::uint8_t> iconData, manifestData;
    // The caller stores the complete archive separately under RES_PACK_ID.
    for (const auto& e : entries) {
        if (e.type == 1) {
            std::wstring name = utf8ToWide(e.name);
            if (name.empty() || name.size() > 32760) { error = L"리소스 파일 이름이 올바르지 않습니다: " + utf8ToWide(e.name); return false; }
            if (!UpdateResourceW(update, MAKEINTRESOURCEW(10), name.c_str(), (WORD)RES_LANG,
                                 const_cast<std::uint8_t*>(e.data.data()), (DWORD)e.data.size())) {
                error = L"파일 리소스를 추가하지 못했습니다: " + name + L" / " + winError(); return false;
            }
        } else if (e.type == 2) iconData = e.data;
        else if (e.type == 3) manifestData = e.data;
        else if (e.type == 4) {
            std::string text(e.data.begin(), e.data.end());
            std::size_t pos = 0;
            while (pos < text.size()) {
                std::size_t end = text.find('\n', pos); if (end == std::string::npos) end = text.size();
                std::size_t eq = text.find('=', pos);
                if (eq != std::string::npos && eq < end) {
                    std::string key = text.substr(pos, eq - pos), value = text.substr(eq + 1, end - eq - 1);
                    Json j; j.kind = Json::Kind::String; j.string = value; versionObject.object[key] = std::move(j);
                }
                pos = end + 1;
            }
            versionJson = &versionObject;
        }
    }
    if (!iconData.empty() && !addIconResources(update, iconData, error)) return false;
    if (!manifestData.empty()) {
        if (!UpdateResourceW(update, MAKEINTRESOURCEW(24), MAKEINTRESOURCEW(isDll ? 2 : 1), (WORD)RES_LANG,
                             manifestData.data(), (DWORD)manifestData.size())) {
            error = L"매니페스트 리소스를 추가하지 못했습니다: " + winError(); return false;
        }
    }
    std::vector<std::uint8_t> versionBlock = makeVersionBlock(versionJson, isDll);
    if (versionBlock.empty() || !UpdateResourceW(update, MAKEINTRESOURCEW(16), MAKEINTRESOURCEW(1), (WORD)RES_LANG,
                                                 versionBlock.data(), (DWORD)versionBlock.size())) {
        error = L"VERSIONINFO 리소스를 만들지 못했습니다: " + winError(); return false;
    }
    return true;
}

[[maybe_unused]] static bool updateBinaryResources(const fs::path& baseBinary, const fs::path& output,
                                  const fs::path& scriptPath, const std::vector<std::uint8_t>& luaDll,
                                  const fs::path& packPath, bool isDll, std::wstring& error) {
    std::vector<std::uint8_t> script;
    if (!readFile(scriptPath, script, error)) return false;
    if (luaDll.empty()) { error = L"lua.exe의 lua.dll 리소스가 비어 있습니다. lua.rc와 lua.dll을 확인하세요."; return false; }
    std::vector<PackEntry> entries; std::vector<std::uint8_t> packBytes;
    if (!packPath.empty()) {
        if (!readFile(packPath, packBytes, error) || !readPack(packPath, entries, error)) return false;
    }
    if (fs::absolute(baseBinary).lexically_normal() == fs::absolute(output).lexically_normal()) { error = L"원본 런타임과 출력 파일이 같습니다."; return false; }
    if (!CopyFileW(widePath(baseBinary).c_str(), widePath(output).c_str(), FALSE)) { error = L"기본 런타임을 출력 파일로 복사하지 못했습니다: " + winError(); return false; }
    HANDLE update = BeginUpdateResourceW(widePath(output).c_str(), FALSE);
    if (!update) { error = L"PE 리소스 편집을 시작하지 못했습니다: " + winError(); return false; }
    bool ok = true;
    if (!UpdateResourceW(update, MAKEINTRESOURCEW(10), MAKEINTRESOURCEW(RES_SCRIPT_ID), (WORD)RES_LANG,
                         script.data(), (DWORD)script.size())) { error = L"스크립트 리소스를 추가하지 못했습니다: " + winError(); ok = false; }
    // UpdateResourceW uses LPVOID even though it only reads the supplied bytes.
    // luaDll is const, so remove constness only at this legacy Win32 API boundary.
    if (ok && !UpdateResourceW(update, MAKEINTRESOURCEW(10), MAKEINTRESOURCEW(RES_LUADLL_ID), (WORD)RES_LANG,
                               const_cast<std::uint8_t*>(luaDll.data()), (DWORD)luaDll.size())) { error = L"Lua DLL 리소스를 추가하지 못했습니다: " + winError(); ok = false; }
    if (ok && !packBytes.empty()) {
        if (!UpdateResourceW(update, MAKEINTRESOURCEW(10), MAKEINTRESOURCEW(RES_PACK_ID), (WORD)RES_LANG,
                             packBytes.data(), (DWORD)packBytes.size())) { error = L".rsrc 패키지를 추가하지 못했습니다: " + winError(); ok = false; }
        if (ok) ok = embedPackageResources(update, entries, isDll, error);
    } else if (ok) {
        std::vector<std::uint8_t> versionBlock = makeVersionBlock(nullptr, isDll);
        if (!UpdateResourceW(update, MAKEINTRESOURCEW(16), MAKEINTRESOURCEW(1), (WORD)RES_LANG,
                             versionBlock.data(), (DWORD)versionBlock.size())) { error = L"기본 VERSIONINFO를 추가하지 못했습니다: " + winError(); ok = false; }
    }
    if (!EndUpdateResourceW(update, ok ? FALSE : TRUE) && ok) { error = L"PE 리소스 변경 사항을 저장하지 못했습니다: " + winError(); ok = false; }
    if (!ok) DeleteFileW(widePath(output).c_str());
    return ok;
}

static bool readResource(HMODULE module, LPCWSTR name, std::vector<std::uint8_t>& data) {
    HRSRC r = FindResourceW(module, name, MAKEINTRESOURCEW(10));
    if (!r) return false;
    HGLOBAL loaded = LoadResource(module, r); if (!loaded) return false;
    const void* p = LockResource(loaded); DWORD n = SizeofResource(module, r);
    if (!p && n) return false;
    const auto* b = static_cast<const std::uint8_t*>(p);
    if (!n) data.clear(); else data.assign(b, b + n);
    return true;
}

#ifdef LUA_LOADER_STUB
class TempDll {
    fs::path path_;
public:
    bool create(const std::vector<std::uint8_t>& data, std::wstring& error) {
        wchar_t dir[MAX_PATH + 2]{}; DWORD n = GetTempPathW(MAX_PATH, dir);
        if (!n || n > MAX_PATH) { error = L"임시 폴더를 찾지 못했습니다: " + winError(); return false; }
        wchar_t name[MAX_PATH + 2]{};
        if (!GetTempFileNameW(dir, L"lrx", 0, name)) { error = L"임시 DLL 파일 이름을 만들지 못했습니다: " + winError(); return false; }
        path_ = name;
        HANDLE h = CreateFileW(widePath(path_).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        if (h == INVALID_HANDLE_VALUE) { error = L"임시 DLL 파일을 만들지 못했습니다: " + winError(); return false; }
        std::size_t done = 0; bool ok = true; DWORD writeError = ERROR_SUCCESS;
        while (done < data.size()) {
            DWORD chunk = (DWORD)std::min<std::size_t>(data.size() - done, 1u << 20), written = 0;
            if (!WriteFile(h, data.data() + done, chunk, &written, nullptr) || written != chunk) {
                ok = false; writeError = GetLastError(); break;
            }
            done += written;
        }
        CloseHandle(h);
        if (!ok) { error = L"임시 DLL 데이터를 기록하지 못했습니다: " + winError(writeError); DeleteFileW(widePath(path_).c_str()); return false; }
        return true;
    }
    const fs::path& path() const { return path_; }
    ~TempDll() { if (!path_.empty()) DeleteFileW(widePath(path_).c_str()); }
};
#endif // LUA_LOADER_STUB

#ifdef LUA_LOADER_STUB
template <typename Function>
static Function getLuaProc(HMODULE dll, const char* name) {
    FARPROC address = GetProcAddress(dll, name);
    Function function = nullptr;
    static_assert(sizeof(function) == sizeof(address), "Windows function pointer sizes must match");
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

static bool loadLuaApi(HMODULE dll, LuaApi& a, std::wstring& error) {
#define LOAD_LUA(member, name) do { a.member = getLuaProc<decltype(a.member)>(dll, name); if (!a.member) { error = L"lua.dll에서 " + utf8ToWide(name) + L" 심볼을 찾지 못했습니다."; return false; } } while (0)
    LOAD_LUA(loadbufferx, "luaL_loadbufferx"); LOAD_LUA(newstate, "luaL_newstate"); LOAD_LUA(close, "lua_close");
    LOAD_LUA(requiref, "luaL_requiref"); LOAD_LUA(pcallk, "lua_pcallk"); LOAD_LUA(tolstring, "lua_tolstring");
    LOAD_LUA(settop, "lua_settop"); LOAD_LUA(gettop, "lua_gettop"); LOAD_LUA(type, "lua_type");
    LOAD_LUA(toboolean, "lua_toboolean");
    LOAD_LUA(pushnumber, "lua_pushnumber"); LOAD_LUA(pushinteger, "lua_pushinteger"); LOAD_LUA(pushboolean, "lua_pushboolean");
    LOAD_LUA(pushnil, "lua_pushnil"); LOAD_LUA(pushlstring, "lua_pushlstring"); LOAD_LUA(pushcclosure, "lua_pushcclosure");
    LOAD_LUA(pushvalue, "lua_pushvalue"); LOAD_LUA(pushlightuserdata, "lua_pushlightuserdata");
    LOAD_LUA(setfield, "lua_setfield"); LOAD_LUA(getfield, "lua_getfield"); LOAD_LUA(getglobal, "lua_getglobal"); LOAD_LUA(setmetatable, "lua_setmetatable");
    LOAD_LUA(rawgeti, "lua_rawgeti"); LOAD_LUA(touserdata, "lua_touserdata");
    LOAD_LUA(checknumber, "luaL_checknumber"); LOAD_LUA(checklstring, "luaL_checklstring"); LOAD_LUA(error, "luaL_error");
    LOAD_LUA(ref, "luaL_ref"); LOAD_LUA(unref, "luaL_unref"); LOAD_LUA(tonumberx, "lua_tonumberx");
    LOAD_LUA(createtable, "lua_createtable"); LOAD_LUA(pushstring, "lua_pushstring");
    LOAD_LUA(rawseti, "lua_rawseti"); LOAD_LUA(setglobal, "lua_setglobal");
    LOAD_LUA(open_base, "luaopen_base"); LOAD_LUA(open_coroutine, "luaopen_coroutine"); LOAD_LUA(open_table, "luaopen_table");
    LOAD_LUA(open_io, "luaopen_io"); LOAD_LUA(open_os, "luaopen_os"); LOAD_LUA(open_string, "luaopen_string");
    LOAD_LUA(open_math, "luaopen_math"); LOAD_LUA(open_utf8, "luaopen_utf8"); LOAD_LUA(open_package, "luaopen_package");
    LOAD_LUA(open_debug, "luaopen_debug");
#undef LOAD_LUA
    return true;
}
#else
static bool loadLuaApi(LuaApi& a, std::wstring&) {
    a.loadbufferx = &luaL_loadbufferx; a.newstate = &luaL_newstate; a.close = &lua_close;
    a.requiref = &luaL_requiref; a.pcallk = &lua_pcallk; a.tolstring = &lua_tolstring;
    a.settop = &lua_settop; a.gettop = &lua_gettop; a.type = &lua_type;
    a.toboolean = &lua_toboolean;
    a.pushnumber = &lua_pushnumber; a.pushinteger = &lua_pushinteger; a.pushboolean = &lua_pushboolean;
    a.pushnil = &lua_pushnil; a.pushlstring = &lua_pushlstring; a.pushcclosure = &lua_pushcclosure;
    a.pushvalue = &lua_pushvalue; a.pushlightuserdata = &lua_pushlightuserdata;
    a.setfield = &lua_setfield; a.getfield = &lua_getfield; a.getglobal = &lua_getglobal; a.setmetatable = &lua_setmetatable;
    a.rawgeti = &lua_rawgeti; a.touserdata = &lua_touserdata;
    a.checknumber = &luaL_checknumber; a.checklstring = &luaL_checklstring; a.error = &luaL_error;
    a.ref = &luaL_ref; a.unref = &luaL_unref; a.tonumberx = &lua_tonumberx;
    a.createtable = &lua_createtable; a.pushstring = &lua_pushstring;
    a.rawseti = &lua_rawseti; a.setglobal = &lua_setglobal;
    a.open_base = &luaopen_base; a.open_coroutine = &luaopen_coroutine; a.open_table = &luaopen_table;
    a.open_io = &luaopen_io; a.open_os = &luaopen_os; a.open_string = &luaopen_string;
    a.open_math = &luaopen_math; a.open_utf8 = &luaopen_utf8; a.open_package = &luaopen_package;
    a.open_debug = &luaopen_debug;
    return true;
}
#endif

// External Lua modules use this API table instead of embedding or linking a second Lua engine.
static LuaApi* g_luaApi = nullptr;
static HMODULE g_currentResourceModule = nullptr;
extern "C" __declspec(dllexport) const LuaApi* __cdecl LuaRuntime_GetLuaAPI() { return g_luaApi; }
extern "C" __declspec(dllexport) HMODULE __cdecl LuaRuntime_GetResourceModule() { return g_currentResourceModule; }

static void openStandardLibraries(lua_State* L, const LuaApi& a) {
    a.requiref(L, "_G", a.open_base, 1); a.settop(L, -2);
    a.requiref(L, "coroutine", a.open_coroutine, 1); a.settop(L, -2);
    a.requiref(L, "table", a.open_table, 1); a.settop(L, -2);
    a.requiref(L, "io", a.open_io, 1); a.settop(L, -2);
    a.requiref(L, "os", a.open_os, 1); a.settop(L, -2);
    a.requiref(L, "string", a.open_string, 1); a.settop(L, -2);
    a.requiref(L, "math", a.open_math, 1); a.settop(L, -2);
    a.requiref(L, "utf8", a.open_utf8, 1); a.settop(L, -2);
    a.requiref(L, "package", a.open_package, 1); a.settop(L, -2);
    a.requiref(L, "debug", a.open_debug, 1); a.settop(L, -2);
}

static void appendPackageSearchPath(lua_State* L, const LuaApi& api, const char* field,
                                    const fs::path& directory, bool nativeModule) {
    if (directory.empty()) return;
    api.getglobal(L, "package");
    if (api.type(L, -1) != 5) { api.settop(L, -2); return; }
    api.getfield(L, -1, field);
    std::size_t oldLength = 0;
    const char* oldValue = api.tolstring(L, -1, &oldLength);
    std::string value = oldValue ? std::string(oldValue, oldLength) : std::string();
    std::string base = wideToUtf8(directory.lexically_normal().wstring());
    if (!base.empty()) {
        if (nativeModule) value += ";" + base + "/?.dll";
        else value += ";" + base + "/?.lua;" + base + "/?/init.lua";
    }
    api.pushlstring(L, value.data(), value.size());
    api.setfield(L, -3, field);
    api.settop(L, -2); // old path
    api.settop(L, -2); // package table
}

static void configureModulePaths(lua_State* L, const LuaApi& api, const fs::path& scriptDirectory) {
    fs::path runtimeDirectory = modulePath(GetModuleHandleW(nullptr)).parent_path();
    appendPackageSearchPath(L, api, "path", scriptDirectory, false);
    appendPackageSearchPath(L, api, "cpath", scriptDirectory, true);
    if (!runtimeDirectory.empty() && runtimeDirectory != scriptDirectory) {
        appendPackageSearchPath(L, api, "path", runtimeDirectory, false);
        appendPackageSearchPath(L, api, "cpath", runtimeDirectory, true);
    }
}

static void cleanupExternalModules(lua_State* L) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) return;
    MODULEENTRY32W entry{}; entry.dwSize = sizeof(entry);
    if (Module32FirstW(snapshot, &entry)) {
        do {
            using CleanupFn = void (__cdecl*)(lua_State*);
            auto cleanup = reinterpret_cast<CleanupFn>(GetProcAddress(entry.hModule, "LuaRuntime_GuiCleanup"));
            if (!cleanup) cleanup = reinterpret_cast<CleanupFn>(GetProcAddress(entry.hModule, "_LuaRuntime_GuiCleanup"));
            if (cleanup) cleanup(L);
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
}

static int runScriptBytes(const std::vector<std::uint8_t>& script, const std::string& chunkName,
                          HMODULE resourceModule, const std::vector<std::string>& scriptArgs,
                          const fs::path& scriptDirectory) {
    configureConsoleEncoding();
    std::wstring error;
    LuaApi api;
#ifdef LUA_LOADER_STUB
    TempDll tempDll;
    std::vector<std::uint8_t> embeddedDll;
    if (!resourceModule || !readResource(resourceModule, MAKEINTRESOURCEW(RES_LUADLL_ID), embeddedDll)) {
        writeError(L"실행 파일에 내장된 lua.dll 리소스가 없습니다.");
        return 2;
    }
    if (!tempDll.create(embeddedDll, error)) { writeError(error); return 2; }
    HMODULE luaDll = LoadLibraryW(widePath(tempDll.path()).c_str());
    if (!luaDll) { writeError(L"내장 lua.dll을 로드하지 못했습니다: " + winError()); return 2; }
    if (!loadLuaApi(luaDll, api, error)) {
        writeError(error); FreeLibrary(luaDll); return 2;
    }
#else
    (void)resourceModule;
    if (!loadLuaApi(api, error)) { writeError(error); return 2; }
#endif

    lua_State* L = api.newstate();
    if (!L) {
        writeError(L"Lua 상태를 생성하지 못했습니다.");
#ifdef LUA_LOADER_STUB
        FreeLibrary(luaDll);
#endif
        return 2;
    }
    g_luaApi = &api;
    g_currentResourceModule = resourceModule ? resourceModule : GetModuleHandleW(nullptr);
    openStandardLibraries(L, api);
    configureModulePaths(L, api, scriptDirectory);

    // Match the usual Lua CLI convention: arg[0] is the script name; arg[1..] are user arguments.
    api.createtable(L, (int)scriptArgs.size() + 1, 0);
    for (std::size_t i = 0; i < scriptArgs.size(); ++i) {
        api.pushstring(L, scriptArgs[i].c_str()); api.rawseti(L, -2, (lua_Integer)i);
    }
    api.setglobal(L, "arg");

    std::size_t scriptSize = script.size();
    const char* source = script.empty() ? "" : reinterpret_cast<const char*>(script.data());
    if (scriptSize >= 3 && (unsigned char)source[0] == 0xEF && (unsigned char)source[1] == 0xBB && (unsigned char)source[2] == 0xBF) {
        source += 3; scriptSize -= 3;
    }
    int status = api.loadbufferx(L, source, scriptSize, chunkName.c_str(), "t");
    if (status == 0) {
        for (std::size_t i = 1; i < scriptArgs.size(); ++i) api.pushstring(L, scriptArgs[i].c_str());
        const int callArgs = scriptArgs.empty() ? 0 : (int)scriptArgs.size() - 1;
        status = api.pcallk(L, callArgs, -1, 0, 0, nullptr);
    }
    int result = 0;
    if (status != 0) {
        std::size_t n = 0; const char* msg = api.tolstring(L, -1, &n);
        std::fflush(nullptr);
        if (msg) writeUtf8Err(std::string("[Lua 오류] ") + std::string(msg, n) + "\n");
        else writeError(L"Lua 오류 메시지를 문자열로 변환하지 못했습니다.");
        result = 1;
    }
    // Lua's standard print() writes through C stdio. Flush every C stream
    // before teardown so script output is not lost or reordered.
    std::fflush(nullptr);
    cleanupExternalModules(L);
    api.close(L);
    g_luaApi = nullptr;
    g_currentResourceModule = nullptr;
#ifdef LUA_LOADER_STUB
    FreeLibrary(luaDll);
#endif
    return result;
}

[[maybe_unused]] static int runFromLuaFile(const fs::path& scriptPath, const std::vector<std::wstring>& args) {
    std::vector<std::uint8_t> script; std::wstring error;
    if (!readFile(scriptPath, script, error)) { writeError(error); return 2; }
    std::vector<std::string> utf8Args; utf8Args.push_back(wideToUtf8(scriptPath.wstring()));
    for (const auto& a : args) utf8Args.push_back(wideToUtf8(a));
    return runScriptBytes(script, "@" + wideToUtf8(scriptPath.wstring()), nullptr, utf8Args, scriptPath.parent_path());
}

static int runEmbedded(HMODULE module, const std::vector<std::string>& extraArgs = {}) {
    std::vector<std::uint8_t> script;
    if (!readResource(module, MAKEINTRESOURCEW(RES_SCRIPT_ID), script)) {
        writeError(L"이 파일에는 Lua 스크립트 리소스가 없습니다."); return 2;
    }
    std::vector<std::string> scriptArgs;
    fs::path sourcePath = modulePath(module);
    scriptArgs.push_back(sourcePath.empty() ? "embedded" : wideToUtf8(sourcePath.wstring()));
    scriptArgs.insert(scriptArgs.end(), extraArgs.begin(), extraArgs.end());
    std::string chunkName = "=embedded";
    return runScriptBytes(script, chunkName, module, scriptArgs, sourcePath.parent_path());
}

[[maybe_unused]] static int runEmbeddedFile(const fs::path& path) {
    HMODULE module = LoadLibraryExW(widePath(path).c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) { writeError(L"입력 PE 파일을 리소스 모드로 열지 못했습니다: " + winError()); return 2; }
    int rc = runEmbedded(module);
    FreeLibrary(module);
    return rc;
}

[[maybe_unused]] static bool extractEmbeddedScript(const fs::path& input, const fs::path& output, std::wstring& error) {
    HMODULE module = LoadLibraryExW(widePath(input).c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) { error = L"입력 PE 파일을 열지 못했습니다: " + winError(); return false; }
    std::vector<std::uint8_t> script;
    bool ok = readResource(module, MAKEINTRESOURCEW(RES_SCRIPT_ID), script);
    FreeLibrary(module);
    if (!ok) { error = L"대상 파일에 Lua 스크립트가 포함되어 있지 않습니다."; return false; }
    return writeFile(output, script, error);
}

[[maybe_unused]] static bool isExtension(const fs::path& path, const wchar_t* ext) {
    std::wstring s = path.extension().wstring();
    std::wstring filename = path.filename().wstring();
    std::wstring e(ext);
    for (auto& c : s) c = (wchar_t)towlower(c);
    for (auto& c : filename) c = (wchar_t)towlower(c);
    for (auto& c : e) c = (wchar_t)towlower(c);
    // std::filesystem treats a filename consisting only of ".lua" as a
    // dotfile with no extension. Accept it as an explicit script filename.
    return s == e || filename == e;
}

[[maybe_unused]] static void printHelp() {
    writeWideOut(
        L"Lua Runtime 사용 설명서\n"
        L"========================\n\n"
        L"일반 실행 (드래그 앤 드롭 지원):\n"
        L"  lua.exe <script.lua> [인수...]\n"
        L"  lua.exe <packed.exe 또는 packed.dll> [인수...]\n\n"
        L"컴파일 / 패키징:\n"
        L"  lua.exe <script.lua> enbin [output.exe] [resources.rsrc]\n"
        L"  lua.exe <script.lua> <resources.rsrc> enbin [output.exe]\n"
        L"  lua.exe <script.lua> dll [output.dll] [resources.rsrc]\n"
        L"  lua.exe <script.lua> <resources.rsrc> dll [output.dll]\n"
        L"  lua.exe <resources.json> rsrc [output.rsrc]\n\n"
        L"소스 복원:\n"
        L"  lua.exe <packed.exe 또는 packed.dll> debin [output.lua]\n\n"
        L"옵션 설명:\n"
        L"  enbin   Lua 소스와 Lua DLL을 실행 파일의 .rsrc에 넣어 독립 EXE 생성\n"
        L"  debin   패키지에 저장된 Lua 소스의 원본 바이트 복원\n"
        L"  dll     Lua 스크립트가 내장된 DLL 생성\n"
        L"  rsrc    JSON 리소스 설명서에서 .rsrc 패키지 생성\n\n"
        L"외부 라이브러리:\n"
        L"  gui.dll       Win32 창, 버튼, 레이블, 입력창 및 클릭 이벤트\n"
        L"  rsrc.dll      실행 파일에 내장된 RCDATA 파일 읽기\n"
        L"  gui.dll과 rsrc.dll은 require(\"gui\"), require(\"rsrc\")로 로드\n"
        L"  math는 Lua 기본 라이브러리로 별도 모듈 설치가 필요하지 않습니다.\n\n"
        L"JSON 리소스 파일 예시:\n"
        L"  {\"icon\":\"app.ico\",\"files\":{\"바나나.txt\":\"banana.txt\"}}\n\n"
        L"예시:\n"
        L"  lua.exe hello.lua\n"
        L"  lua.exe hello.lua enbin hello.exe\n"
        L"  lua.exe resources.json rsrc resources.rsrc\n"
        L"  lua.exe hello.lua resources.rsrc enbin hello.exe\n"
        L"  lua.exe hello.exe debin recovered.lua\n\n"
        L"도움말: lua.exe --help  또는  lua.exe -h\n"
        L"스크립트 실행 시 런타임 배너나 성공 안내문은 출력하지 않습니다.\n"
        L"콘솔에는 스크립트가 직접 출력한 내용과 오류만 표시됩니다.\n");
}

#ifndef LUA_RUNTIME_DLL
#ifdef LUA_LOADER_STUB
int main() {
    initializeConsoleStreams();
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        writeError(L"명령줄을 해석하지 못했습니다.");
        return 2;
    }

    HMODULE self = GetModuleHandleW(nullptr);
    std::vector<std::uint8_t> script;
    if (!readResource(self, MAKEINTRESOURCEW(RES_SCRIPT_ID), script)) {
        writeError(L"이 실행 파일에는 Lua 스크립트가 내장되어 있지 않습니다.");
        LocalFree(argv);
        return 2;
    }

    std::vector<std::string> extra;
    for (int i = 1; i < argc; ++i) extra.push_back(wideToUtf8(argv[i]));
    LocalFree(argv);
    return runEmbedded(self, extra);
}
#else
int main() {
    initializeConsoleStreams();
    int argc = 0; LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) { writeError(L"명령줄을 해석하지 못했습니다."); return 2; }

    // A packaged EXE must run its own script when launched by double-click,
    // including when normal command-line arguments are supplied.
    HMODULE self = GetModuleHandleW(nullptr);
    std::vector<std::uint8_t> selfScript;
    if (readResource(self, MAKEINTRESOURCEW(RES_SCRIPT_ID), selfScript)) {
        std::vector<std::string> extra;
        for (int i = 1; i < argc; ++i) extra.push_back(wideToUtf8(argv[i]));
        LocalFree(argv);
        return runEmbedded(self, extra);
    }

    if (argc <= 1 || (argc == 2 &&
        (std::wcscmp(argv[1], L"--help") == 0 ||
         std::wcscmp(argv[1], L"-h") == 0 ||
         std::wcscmp(argv[1], L"/?") == 0 ||
         std::wcscmp(argv[1], L"help") == 0))) {
        printHelp();
        LocalFree(argv);
        return 0;
    }
    std::vector<std::wstring> a;
    for (int i = 0; i < argc; ++i) a.emplace_back(argv[i]);
    LocalFree(argv);

    fs::path input = a[1];
    const int count = (int)a.size();
    int modeAt = -1; fs::path packPath;
    if (count >= 3 && (a[2] == L"enbin" || a[2] == L"debin" || a[2] == L"dll" || a[2] == L"rsrc")) modeAt = 2;
    else if (count >= 4 && isExtension(a[2], L".rsrc") && (a[3] == L"enbin" || a[3] == L"dll")) { packPath = a[2]; modeAt = 3; }

    if (modeAt >= 0) {
        std::wstring mode = a[modeAt];
        int outputAt = modeAt + 1;
        if (mode == L"rsrc") {
            fs::path output = outputAt < count ? fs::path(a[outputAt]) : defaultOutput(input, L".rsrc");
            std::wstring error;
            if (!isExtension(input, L".json")) { writeError(L"rsrc 입력은 .json 파일이어야 합니다."); return 2; }
            if (!makeResourcePack(input, output, error)) { writeError(error); return 2; }
            writeSuccess(L".rsrc 패키지를 생성했습니다: " + output.wstring()); return 0;
        }
        if (mode == L"debin") {
            fs::path output = outputAt < count ? fs::path(a[outputAt]) : defaultOutput(input, L".lua");
            std::wstring error;
            if (!extractEmbeddedScript(input, output, error)) { writeError(error); return 2; }
            writeSuccess(L"Lua 소스를 복원했습니다: " + output.wstring()); return 0;
        }
        if (!isExtension(input, L".lua")) { writeError(L"enbin/dll 입력은 .lua 파일이어야 합니다."); return 2; }
        fs::path output;
        if (outputAt < count && !isExtension(a[outputAt], L".rsrc")) output = a[outputAt];
        else output = defaultOutput(input, mode == L"enbin" ? L".exe" : L".dll");
        if (modeAt == 2 && outputAt < count && isExtension(a[outputAt], L".rsrc")) packPath = a[outputAt];
        if (modeAt == 2 && outputAt + 1 < count && isExtension(a[outputAt + 1], L".rsrc")) packPath = a[outputAt + 1];
        fs::path runtime = currentRuntimePath();
        const bool isDll = mode == L"dll";
        fs::path baseBinary = runtime.parent_path() / (isDll ? L"lua_runtime.dll" : L"lua_stub.exe");
        std::vector<std::uint8_t> luaDll;
        if (!readResource(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(RES_LUADLL_ID), luaDll) || luaDll.empty()) {
            writeError(L"lua.exe에 내장된 lua.dll 리소스를 읽지 못했습니다. lua.rc와 lua.dll을 확인하세요.");
            return 2;
        }
        if (!fs::exists(baseBinary)) {
            writeError(L"로더 템플릿이 없습니다: " + baseBinary.wstring() + L"\n"
                       L"  build.bat으로 lua_stub.exe와 lua_runtime.dll을 함께 빌드하세요."); return 2;
        }
        std::wstring error;
        if (!updateBinaryResources(baseBinary, output, input, luaDll, packPath, isDll, error)) {
            writeError(error); return 2;
        }
        writeSuccess(std::wstring(isDll ? L"DLL" : L"EXE") + L" 패키징을 완료했습니다: " + output.wstring());
        return 0;
    }

    // With no mode: execute a .lua source, or launch a previously packaged PE.
    if (isExtension(input, L".lua")) {
        std::vector<std::wstring> scriptArgs;
        for (int i = 2; i < count; ++i) scriptArgs.push_back(a[i]);
        return runFromLuaFile(input, scriptArgs);
    }
    if (isExtension(input, L".exe") || isExtension(input, L".dll")) return runEmbeddedFile(input);
    if (isExtension(input, L".json")) {
        writeError(L"JSON은 직접 실행할 수 없습니다. 리소스 패키지는 'rsrc' 명령으로 생성하세요."); return 2;
    }
    writeError(L"지원하지 않는 입력 파일 형식입니다: " + input.filename().wstring());
    writeWideOut(L"\n");
    printHelp();
    return 2;
}
#endif // LUA_LOADER_STUB
#else
static HMODULE g_runtimeModule = nullptr;
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { g_runtimeModule = instance; }
    else if (reason == DLL_PROCESS_DETACH) { g_runtimeModule = nullptr; }
    return TRUE;
}
extern "C" __declspec(dllexport) int __cdecl LuaRuntime_Run(void) {
    configureConsoleEncoding();
    if (!g_runtimeModule) { writeError(L"Lua Runtime DLL이 초기화되지 않았습니다."); return 2; }
    return runEmbedded(g_runtimeModule);
}
extern "C" __declspec(dllexport) int __cdecl LuaRuntime_RunArgs(int argc, const char** argv) {
    configureConsoleEncoding();
    if (!g_runtimeModule) { writeError(L"Lua Runtime DLL이 초기화되지 않았습니다."); return 2; }
    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) if (argv && argv[i]) args.emplace_back(argv[i]);
    return runEmbedded(g_runtimeModule, args);
}
extern "C" __declspec(dllexport) const char* __cdecl LuaRuntime_Version(void) {
    return "Lua Runtime 5.5.1 / x86";
}
#endif
