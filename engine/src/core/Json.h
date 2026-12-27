#ifndef GAMEENGINEQ_CORE_JSON_H
#define GAMEENGINEQ_CORE_JSON_H

#include <map>
#include <string>
#include <vector>

// 轻量自包含 JSON（零外部依赖）：支持 UTF-8 字符串、\uXXXX 转义（含代理对）、对象/数组/数值/布尔/null。
namespace gamejson {

    struct Value {
        enum class Type { Null, Bool, Number, String, Array, Object };

        Type type = Type::Null;
        bool b = false;
        double n = 0.0;
        std::string s;
        std::vector<Value> arr;
        std::map<std::string, Value> obj;

        static Value null() { return Value{}; }
        static Value ofBool(bool v) { Value x; x.type = Type::Bool; x.b = v; return x; }
        static Value ofNum(double v) { Value x; x.type = Type::Number; x.n = v; return x; }
        static Value ofInt(long long v) { return ofNum(static_cast<double>(v)); }
        static Value ofStr(const std::string& v) { Value x; x.type = Type::String; x.s = v; return x; }
        static Value ofArray() { Value x; x.type = Type::Array; return x; }
        static Value ofObject() { Value x; x.type = Type::Object; return x; }

        bool isNull() const { return type == Type::Null; }
        bool isObject() const { return type == Type::Object; }
        bool isArray() const { return type == Type::Array; }

        bool contains(const std::string& key) const {
            return isObject() && obj.find(key) != obj.end();
        }
        const Value& get(const std::string& key) const {
            static const Value kNull{};
            if (!isObject()) return kNull;
            const auto it = obj.find(key);
            return it == obj.end() ? kNull : it->second;
        }
        void set(const std::string& key, Value v) {
            type = Type::Object;
            obj[key] = std::move(v);
        }
        void push(Value v) {
            type = Type::Array;
            arr.push_back(std::move(v));
        }

        std::string asString(const std::string& def = "") const {
            return type == Type::String ? s : def;
        }
        double asNumber(double def = 0.0) const {
            return type == Type::Number ? n : def;
        }
        int asInt(int def = 0) const {
            return type == Type::Number ? static_cast<int>(n) : def;
        }
        bool asBool(bool def = false) const {
            return type == Type::Bool ? b : def;
        }

        std::string dump(int indentSpaces = 2) const;
        static bool parse(const std::string& text, Value& out, std::string* error = nullptr);
    };

} // namespace gamejson

#endif // GAMEENGINEQ_CORE_JSON_H
