#pragma once
// Minimal, dependency-free reader for xdBot macros (GDR v1: MessagePack ".gdr" and JSON ".gdr.json").
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace automacro {

    // One button event (shared by native macros and imported xdBot macros).
    struct Input {
        int frame;      // physics frame
        int button;     // 1 = jump, 2/3 = platformer left/right
        bool down;
        bool player2;
    };

namespace gdr {

    struct Value {
        enum class Type { Nil, Bool, Int, Float, Str, Arr, Map };
        Type type = Type::Nil;
        bool b = false;
        int64_t i = 0;
        double f = 0.0;
        std::string s;
        std::vector<Value> arr;         // array items, or map values
        std::vector<std::string> keys;  // map keys (parallel to arr)

        Value const* get(std::string_view key) const {
            if (type != Type::Map) return nullptr;
            for (size_t n = 0; n < keys.size(); ++n) {
                if (keys[n] == key) return &arr[n];
            }
            return nullptr;
        }
        int64_t asInt(int64_t def = 0) const {
            switch (type) {
                case Type::Int: return i;
                case Type::Float: return static_cast<int64_t>(f);
                case Type::Bool: return b ? 1 : 0;
                default: return def;
            }
        }
        double asDouble(double def = 0.0) const {
            if (type == Type::Float) return f;
            if (type == Type::Int) return static_cast<double>(i);
            return def;
        }
        bool asBool(bool def = false) const {
            if (type == Type::Bool) return b;
            if (type == Type::Int) return i != 0;
            return def;
        }
    };

    // ---------- MessagePack ----------
    struct MpReader {
        uint8_t const* p = nullptr;
        uint8_t const* end = nullptr;
        bool ok = true;
        int depth = 0;

        size_t left() const { return static_cast<size_t>(end - p); }
        uint64_t be(size_t n) {
            uint64_t v = 0;
            for (size_t k = 0; k < n; ++k) v = (v << 8) | *p++;
            return v;
        }
        bool need(size_t n) {
            if (left() < n) { ok = false; return false; }
            return true;
        }

        Value read() {
            Value v;
            if (!ok || left() < 1 || depth > 64) { ok = false; return v; }
            uint8_t t = *p++;

            auto setInt = [&](int64_t x) { v.type = Value::Type::Int; v.i = x; };
            auto readStr = [&](size_t n) {
                if (left() < n) { ok = false; return; }
                v.type = Value::Type::Str;
                v.s.assign(reinterpret_cast<char const*>(p), n);
                p += n;
            };
            auto readArr = [&](size_t n) {
                if (n > left()) { ok = false; return; }
                v.type = Value::Type::Arr;
                ++depth;
                for (size_t k = 0; k < n && ok; ++k) v.arr.push_back(read());
                --depth;
            };
            auto readMap = [&](size_t n) {
                if (n * 2 > left()) { ok = false; return; }
                v.type = Value::Type::Map;
                ++depth;
                for (size_t k = 0; k < n && ok; ++k) {
                    Value key = read();
                    Value val = read();
                    if (!ok) break;
                    v.keys.push_back(key.type == Value::Type::Str ? key.s : std::to_string(key.i));
                    v.arr.push_back(std::move(val));
                }
                --depth;
            };

            if (t <= 0x7f) setInt(t);
            else if (t >= 0xe0) setInt(static_cast<int8_t>(t));
            else if ((t & 0xe0) == 0xa0) readStr(t & 0x1f);
            else if ((t & 0xf0) == 0x90) readArr(t & 0x0f);
            else if ((t & 0xf0) == 0x80) readMap(t & 0x0f);
            else switch (t) {
                case 0xc0: break;
                case 0xc2: v.type = Value::Type::Bool; v.b = false; break;
                case 0xc3: v.type = Value::Type::Bool; v.b = true; break;
                case 0xc4: if (need(1)) { size_t n = be(1); if (need(n)) p += n; } break;
                case 0xc5: if (need(2)) { size_t n = be(2); if (need(n)) p += n; } break;
                case 0xc6: if (need(4)) { size_t n = be(4); if (need(n)) p += n; } break;
                case 0xca: if (need(4)) {
                    uint32_t u = static_cast<uint32_t>(be(4)); float fl;
                    std::memcpy(&fl, &u, 4);
                    v.type = Value::Type::Float; v.f = fl;
                } break;
                case 0xcb: if (need(8)) {
                    uint64_t u = be(8); double d;
                    std::memcpy(&d, &u, 8);
                    v.type = Value::Type::Float; v.f = d;
                } break;
                case 0xcc: if (need(1)) setInt(static_cast<int64_t>(be(1))); break;
                case 0xcd: if (need(2)) setInt(static_cast<int64_t>(be(2))); break;
                case 0xce: if (need(4)) setInt(static_cast<int64_t>(be(4))); break;
                case 0xcf: if (need(8)) setInt(static_cast<int64_t>(be(8))); break;
                case 0xd0: if (need(1)) setInt(static_cast<int8_t>(be(1))); break;
                case 0xd1: if (need(2)) setInt(static_cast<int16_t>(be(2))); break;
                case 0xd2: if (need(4)) setInt(static_cast<int32_t>(be(4))); break;
                case 0xd3: if (need(8)) setInt(static_cast<int64_t>(be(8))); break;
                case 0xd9: if (need(1)) readStr(be(1)); break;
                case 0xda: if (need(2)) readStr(be(2)); break;
                case 0xdb: if (need(4)) readStr(be(4)); break;
                case 0xdc: if (need(2)) readArr(be(2)); break;
                case 0xdd: if (need(4)) readArr(be(4)); break;
                case 0xde: if (need(2)) readMap(be(2)); break;
                case 0xdf: if (need(4)) readMap(be(4)); break;
                default: ok = false; break;
            }
            return v;
        }
    };

    // ---------- JSON ----------
    struct JsonReader {
        std::string_view s;
        size_t pos = 0;
        bool ok = true;
        int depth = 0;

        void ws() {
            while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
        }
        bool eat(char c) {
            ws();
            if (pos < s.size() && s[pos] == c) { ++pos; return true; }
            return false;
        }

        std::string str() {
            std::string out;
            ws();
            if (pos >= s.size() || s[pos] != '"') { ok = false; return out; }
            ++pos;
            while (pos < s.size() && s[pos] != '"') {
                char c = s[pos++];
                if (c != '\\' || pos >= s.size()) { out += c; continue; }
                char e = s[pos++];
                switch (e) {
                    case 'n': out += '\n'; break;
                    case 't': out += '\t'; break;
                    case 'r': out += '\r'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'u': {
                        if (pos + 4 > s.size()) { ok = false; return out; }
                        unsigned cp = static_cast<unsigned>(std::strtoul(std::string(s.substr(pos, 4)).c_str(), nullptr, 16));
                        pos += 4;
                        if (cp < 0x80) out += static_cast<char>(cp);
                        else if (cp < 0x800) {
                            out += static_cast<char>(0xC0 | (cp >> 6));
                            out += static_cast<char>(0x80 | (cp & 0x3F));
                        } else {
                            out += static_cast<char>(0xE0 | (cp >> 12));
                            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                            out += static_cast<char>(0x80 | (cp & 0x3F));
                        }
                        break;
                    }
                    default: out += e; break;
                }
            }
            if (pos >= s.size()) { ok = false; return out; }
            ++pos;
            return out;
        }

        Value value() {
            Value v;
            ws();
            if (!ok || pos >= s.size() || depth > 64) { ok = false; return v; }
            char c = s[pos];
            if (c == '{') {
                ++pos; ++depth;
                v.type = Value::Type::Map;
                if (eat('}')) { --depth; return v; }
                while (ok) {
                    std::string k = str();
                    if (!ok || !eat(':')) { ok = false; break; }
                    Value val = value();
                    if (!ok) break;
                    v.keys.push_back(std::move(k));
                    v.arr.push_back(std::move(val));
                    if (eat(',')) continue;
                    if (eat('}')) break;
                    ok = false;
                }
                --depth;
            } else if (c == '[') {
                ++pos; ++depth;
                v.type = Value::Type::Arr;
                if (eat(']')) { --depth; return v; }
                while (ok) {
                    Value val = value();
                    if (!ok) break;
                    v.arr.push_back(std::move(val));
                    if (eat(',')) continue;
                    if (eat(']')) break;
                    ok = false;
                }
                --depth;
            } else if (c == '"') {
                v.type = Value::Type::Str;
                v.s = str();
            } else if (s.substr(pos, 4) == "true") {
                pos += 4; v.type = Value::Type::Bool; v.b = true;
            } else if (s.substr(pos, 5) == "false") {
                pos += 5; v.type = Value::Type::Bool; v.b = false;
            } else if (s.substr(pos, 4) == "null") {
                pos += 4;
            } else {
                size_t st = pos;
                bool isFloat = false;
                while (pos < s.size() && (std::isdigit(static_cast<unsigned char>(s[pos])) ||
                       s[pos] == '-' || s[pos] == '+' || s[pos] == '.' || s[pos] == 'e' || s[pos] == 'E')) {
                    if (s[pos] == '.' || s[pos] == 'e' || s[pos] == 'E') isFloat = true;
                    ++pos;
                }
                if (st == pos) { ok = false; return v; }
                std::string num(s.substr(st, pos - st));
                if (isFloat) { v.type = Value::Type::Float; v.f = std::strtod(num.c_str(), nullptr); }
                else { v.type = Value::Type::Int; v.i = std::strtoll(num.c_str(), nullptr, 10); }
            }
            return v;
        }
    };

    // ---------- Replay ----------
    struct Replay {
        int64_t levelId = 0;
        std::string levelName;
        double framerate = 240.0;
        std::vector<Input> inputs;
    };

    // ---------- GDR2 (binary, used by Eclipse Menu) ----------
    struct BinReader {
        uint8_t const* p = nullptr;
        uint8_t const* end = nullptr;
        bool ok = true;

        size_t left() const { return static_cast<size_t>(end - p); }
        uint8_t byte() {
            if (p >= end) { ok = false; return 0; }
            return *p++;
        }
        uint64_t varint() {
            uint64_t v = 0;
            int shift = 0;
            while (ok) {
                if (p >= end || shift > 63) { ok = false; return 0; }
                uint8_t b = *p++;
                v |= static_cast<uint64_t>(b & 0x7f) << shift;
                if (!(b & 0x80)) break;
                shift += 7;
            }
            return v;
        }
        std::string cstr() {
            std::string s;
            while (p < end && *p) s += static_cast<char>(*p++);
            if (p >= end) { ok = false; return s; }
            ++p; // terminator
            return s;
        }
        void skip(uint64_t n) {
            if (n > left()) { ok = false; return; }
            p += n;
        }
    };



    inline bool parseGdr2Impl(std::string const& data, Replay& out, int extMode) {
        BinReader r;
        r.p = reinterpret_cast<uint8_t const*>(data.data()) + 3; // skip "GDR"
        r.end = reinterpret_cast<uint8_t const*>(data.data()) + data.size();

        r.varint();                          // format version
        std::string tag = r.cstr();          // input tag
        r.cstr();                            // author
        r.cstr();                            // description
        r.varint();                          // duration
        r.varint();                          // game version
        uint64_t fps = r.varint();           // framerate
        r.varint();                          // seed
        r.varint();                          // coins
        r.byte();                            // ldm
        bool platformer = r.byte() != 0;     // platformer
        r.cstr();                            // bot name
        r.varint();                          // bot version
        out.levelId = static_cast<int64_t>(r.varint());
        out.levelName = r.cstr();
        r.skip(r.varint());                  // replay extension block
        if (!r.ok) return false;
        if (fps > 0) out.framerate = static_cast<double>(fps);

        uint64_t deaths = r.varint();        // death frames (delta-encoded) - skipped
        if (!r.ok || deaths > r.left()) return false;
        for (uint64_t k = 0; k < deaths && r.ok; ++k) r.varint();

        uint64_t total = r.varint();
        uint64_t p1 = r.varint();
        if (!r.ok || total > r.left() || p1 > total) return false;

        bool hasExt = extMode == 0 ? !tag.empty() : extMode == 1; // custom input type: each input has an extension block
        out.inputs.clear();
        uint64_t prev = 0;
        for (uint64_t k = 0; k < total && r.ok; ++k) {
            if (k == p1) prev = 0;           // player 2 inputs restart their delta chain
            uint8_t b = r.byte();
            bool cont = (b & 1) != 0;
            bool down = (b & 2) != 0;
            int button = 1;
            uint64_t delta;
            int shift;
            if (platformer) {
                button = (b >> 2) & 3;       // 0 none, 1 jump, 2 left, 3 right
                delta = b >> 4;
                shift = 4;
            } else {
                delta = b >> 2;
                shift = 6;
            }
            while (cont && r.ok) {
                uint8_t c = r.byte();
                if (shift > 63) { r.ok = false; break; }
                delta |= static_cast<uint64_t>(c & 0x7f) << shift;
                shift += 7;
                cont = (c & 0x80) != 0;
            }
            if (hasExt) r.skip(r.varint());
            if (!r.ok) return false;
            prev += delta;
            if (button < 1 || button > 3 || prev > 0x7fffffffull) continue;
            out.inputs.push_back({static_cast<int>(prev), button, down, k >= p1});
        }
        if (!r.ok || out.inputs.empty()) return false;
        std::stable_sort(out.inputs.begin(), out.inputs.end(),
            [](Input const& a, Input const& b) { return a.frame < b.frame; });
        return true;
    }


    // Tries the layout implied by the input tag first, then both alternatives.
    inline bool parseGdr2(std::string const& data, Replay& out) {
        for (int mode : {0, 1, 2}) {
            Replay tmp;
            if (parseGdr2Impl(data, tmp, mode)) {
                out = std::move(tmp);
                return true;
            }
        }
        return false;
    }

    enum class ParseResult { Ok, Unsupported, Invalid };

    inline ParseResult parse(std::string const& data, Replay& out) {
        if (data.size() < 2) return ParseResult::Invalid;
        // New binary GDR2 files start with the ASCII magic "GDR": not supported here.
        if (data.compare(0, 3, "GDR") == 0) {
            return parseGdr2(data, out) ? ParseResult::Ok : ParseResult::Invalid;
        }

        Value root;
        size_t k = 0;
        while (k < data.size() && std::isspace(static_cast<unsigned char>(data[k]))) ++k;
        if (k < data.size() && data[k] == '{') {
            JsonReader r;
            r.s = data;
            root = r.value();
            if (!r.ok) return ParseResult::Invalid;
        } else {
            MpReader r;
            r.p = reinterpret_cast<uint8_t const*>(data.data());
            r.end = r.p + data.size();
            root = r.read();
            if (!r.ok) return ParseResult::Invalid;
        }
        if (root.type != Value::Type::Map) return ParseResult::Invalid;

        if (auto lv = root.get("level")) {
            if (auto id = lv->get("id")) out.levelId = id->asInt();
            if (auto nm = lv->get("name")) out.levelName = nm->s;
        }
        if (auto fr = root.get("framerate")) out.framerate = fr->asDouble(240.0);

        auto ins = root.get("inputs");
        if (!ins || ins->type != Value::Type::Arr) return ParseResult::Invalid;
        out.inputs.clear();
        for (auto const& e : ins->arr) {
            if (e.type != Value::Type::Map) continue;
            auto fr = e.get("frame");
            if (!fr) continue;
            auto btn = e.get("btn");
            if (!btn) btn = e.get("button");
            auto p2 = e.get("2p");
            if (!p2) p2 = e.get("player2");
            auto dn = e.get("down");
            Input in{};
            in.frame = static_cast<int>(fr->asInt());
            in.button = btn ? static_cast<int>(btn->asInt(1)) : 1;
            in.player2 = p2 && p2->asBool();
            in.down = dn && dn->asBool();
            if (in.frame < 0 || in.button < 1 || in.button > 3) continue;
            out.inputs.push_back(in);
        }
        if (out.inputs.empty()) return ParseResult::Invalid;
        std::stable_sort(out.inputs.begin(), out.inputs.end(),
            [](Input const& a, Input const& b) { return a.frame < b.frame; });
        return ParseResult::Ok;
    }
}
}
