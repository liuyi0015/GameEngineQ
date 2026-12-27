#include "Json.h"
#include "../Config.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace {
    void appendUtf8(std::string& out, unsigned codePoint) {
        if (codePoint <= 0x7F) {
            out.push_back(static_cast<char>(codePoint));
        } else if (codePoint <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (codePoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else if (codePoint <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (codePoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (codePoint >> 18)));
            out.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codePoint & 0x3F)));
        }
    }

    std::string escapeString(const std::string& s) {
        std::string out;
        out.reserve(s.size() + 8);
        for (unsigned char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out.push_back(static_cast<char>(c));
                    }
            }
        }
        return out;
    }

    void dumpValue(const gamejson::Value& v, std::string& out, int indent, int depth) {
        using Type = gamejson::Value::Type;
        const std::string pad(indent > 0 ? static_cast<size_t>((depth + 1) * indent) : 0, ' ');
        const std::string closePad(indent > 0 ? static_cast<size_t>(depth * indent) : 0, ' ');
        switch (v.type) {
            case Type::Null: out += "null"; break;
            case Type::Bool: out += v.b ? "true" : "false"; break;
            case Type::Number: {
                if (std::isfinite(v.n) && std::floor(v.n) == v.n && std::fabs(v.n) < 1e15) {
                    out += std::to_string(static_cast<long long>(v.n));
                } else {
                    char buf[64];
                    std::snprintf(buf, sizeof(buf), "%.17g", v.n);
                    out += buf;
                }
                break;
            }
            case Type::String:
                out.push_back('"');
                out += escapeString(v.s);
                out.push_back('"');
                break;
            case Type::Array: {
                if (v.arr.empty()) { out += "[]"; break; }
                out.push_back('[');
                for (size_t i = 0; i < v.arr.size(); ++i) {
                    if (i > 0) out.push_back(',');
                    if (indent > 0) { out.push_back('\n'); out += pad; }
                    dumpValue(v.arr[i], out, indent, depth + 1);
                }
                if (indent > 0) { out.push_back('\n'); out += closePad; }
                out.push_back(']');
                break;
            }
            case Type::Object: {
                if (v.obj.empty()) { out += "{}"; break; }
                out.push_back('{');
                bool first = true;
                for (const auto& [k, val] : v.obj) {
                    if (!first) out.push_back(',');
                    first = false;
                    if (indent > 0) { out.push_back('\n'); out += pad; }
                    out.push_back('"');
                    out += escapeString(k);
                    out += "\":";
                    if (indent > 0) out.push_back(' ');
                    dumpValue(val, out, indent, depth + 1);
                }
                if (indent > 0) { out.push_back('\n'); out += closePad; }
                out.push_back('}');
                break;
            }
        }
    }

    class Parser {
    public:
        const std::string& text;
        size_t pos = 0;
        std::string err;

        explicit Parser(const std::string& t) : text(t) {}

        void skipWs() {
            while (pos < text.size()) {
                const char c = text[pos];
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos;
                else break;
            }
        }

        bool fail(const std::string& msg) {
            if (err.empty()) err = msg + " at offset " + std::to_string(pos);
            return false;
        }

        bool matchLiteral(const char* lit) {
            size_t i = 0;
            while (lit[i] != '\0') {
                if (pos + i >= text.size() || text[pos + i] != lit[i]) return false;
                ++i;
            }
            pos += i;
            return true;
        }

        bool parseHex4(unsigned& out) {
            if (pos + 4 > text.size()) return false;
            out = 0;
            for (int i = 0; i < 4; ++i) {
                char c = text[pos++];
                out <<= 4;
                if (c >= '0' && c <= '9') out |= static_cast<unsigned>(c - '0');
                else if (c >= 'a' && c <= 'f') out |= static_cast<unsigned>(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') out |= static_cast<unsigned>(c - 'A' + 10);
                else return false;
            }
            return true;
        }

        bool parseString(std::string& out) {
            if (pos >= text.size() || text[pos] != '"') return fail("expected string");
            ++pos;
            out.clear();
            while (pos < text.size()) {
                char c = text[pos++];
                if (c == '"') return true;
                if (c != '\\') {
                    out.push_back(c);
                    continue;
                }
                if (pos >= text.size()) return fail("bad escape eof");
                char esc = text[pos++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        unsigned cp = 0;
                        if (!parseHex4(cp)) return fail("bad \\u hex");
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos + 2 <= text.size() &&
                            text[pos] == '\\' && text[pos + 1] == 'u') {
                            size_t saved = pos;
                            pos += 2;
                            unsigned low = 0;
                            if (parseHex4(low) && low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            } else {
                                pos = saved;
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default: return fail("unknown escape");
                }
            }
            return fail("unterminated string");
        }

        bool parseValue(gamejson::Value& out, int depth) {
            if (depth > engine::config::kJsonMaxDepth) return fail("max depth exceeded");
            skipWs();
            if (pos >= text.size()) return fail("unexpected eof");
            const char c = text[pos];
            if (c == '"') {
                std::string s;
                if (!parseString(s)) return false;
                out = gamejson::Value::ofStr(s);
                return true;
            }
            if (c == '{') {
                ++pos;
                out = gamejson::Value::ofObject();
                skipWs();
                if (pos < text.size() && text[pos] == '}') { ++pos; return true; }
                while (true) {
                    skipWs();
                    std::string key;
                    if (!parseString(key)) return false;
                    skipWs();
                    if (pos >= text.size() || text[pos] != ':') return fail("expected ':'");
                    ++pos;
                    gamejson::Value val;
                    if (!parseValue(val, depth + 1)) return false;
                    out.obj[key] = std::move(val);
                    skipWs();
                    if (pos < text.size() && text[pos] == ',') { ++pos; continue; }
                    if (pos < text.size() && text[pos] == '}') { ++pos; return true; }
                    return fail("expected ',' or '}'");
                }
            }
            if (c == '[') {
                ++pos;
                out = gamejson::Value::ofArray();
                skipWs();
                if (pos < text.size() && text[pos] == ']') { ++pos; return true; }
                while (true) {
                    gamejson::Value val;
                    if (!parseValue(val, depth + 1)) return false;
                    out.arr.push_back(std::move(val));
                    skipWs();
                    if (pos < text.size() && text[pos] == ',') { ++pos; continue; }
                    if (pos < text.size() && text[pos] == ']') { ++pos; return true; }
                    return fail("expected ',' or ']'");
                }
            }
            if (c == 't') { if (matchLiteral("true")) { out = gamejson::Value::ofBool(true); return true; } return fail("bad literal"); }
            if (c == 'f') { if (matchLiteral("false")) { out = gamejson::Value::ofBool(false); return true; } return fail("bad literal"); }
            if (c == 'n') { if (matchLiteral("null")) { out = gamejson::Value::null(); return true; } return fail("bad literal"); }

            // 数值
            const char* start = text.c_str() + pos;
            char* endPtr = nullptr;
            const double num = std::strtod(start, &endPtr);
            if (endPtr == start) return fail("bad number");
            pos += static_cast<size_t>(endPtr - start);
            out = gamejson::Value::ofNum(num);
            return true;
        }
    };
}

std::string gamejson::Value::dump(int indentSpaces) const {
    std::string out;
    dumpValue(*this, out, indentSpaces, 0);
    return out;
}

bool gamejson::Value::parse(const std::string& text, Value& out, std::string* error) {
    Parser p(text);
    // 跳过 UTF-8 BOM
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        p.pos = 3;
    }
    Value tmp;
    if (!p.parseValue(tmp, 0)) {
        if (error) *error = p.err;
        return false;
    }
    p.skipWs();
    if (p.pos != text.size()) {
        if (error) *error = "trailing characters after JSON at offset " + std::to_string(p.pos);
        return false;
    }
    out = std::move(tmp);
    return true;
}
