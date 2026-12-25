#pragma once
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace mjson
{
struct Value
{
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool bVal = false;
    double nVal = 0.0;
    std::string sVal;
    std::vector<Value> aVal;
    std::map<std::string, Value> oVal;

    static Value Null() { return Value{}; }
    static Value Bool(bool b) { Value v; v.type = Type::Bool; v.bVal = b; return v; }
    static Value Num(double n) { Value v; v.type = Type::Number; v.nVal = n; return v; }
    static Value Str(const std::string& s) { Value v; v.type = Type::String; v.sVal = s; return v; }
    static Value Arr() { Value v; v.type = Type::Array; return v; }
    static Value Obj() { Value v; v.type = Type::Object; return v; }

    bool IsNull() const { return type == Type::Null; }
    bool IsBool() const { return type == Type::Bool; }
    bool IsNumber() const { return type == Type::Number; }
    bool IsString() const { return type == Type::String; }
    bool IsArray() const { return type == Type::Array; }
    bool IsObject() const { return type == Type::Object; }

    double AsNumber(double def = 0.0) const { return type == Type::Number ? nVal : def; }
    int AsInt(int def = 0) const { return type == Type::Number ? static_cast<int>(std::llround(nVal)) : def; }
    float AsFloat(float def = 0.0f) const { return type == Type::Number ? static_cast<float>(nVal) : def; }
    bool AsBool(bool def = false) const { return type == Type::Bool ? bVal : def; }
    std::string AsString(const std::string& def = "") const { return type == Type::String ? sVal : def; }

    bool Has(const std::string& k) const { return type == Type::Object && oVal.find(k) != oVal.end(); }
    const Value& Get(const std::string& k) const
    {
        static const Value kNull;
        if (type != Type::Object) return kNull;
        auto it = oVal.find(k);
        return it != oVal.end() ? it->second : kNull;
    }
    Value& operator[](const std::string& k)
    {
        if (type != Type::Object) { type = Type::Object; oVal.clear(); }
        return oVal[k];
    }
    void Push(Value v)
    {
        if (type != Type::Array) { type = Type::Array; aVal.clear(); }
        aVal.push_back(std::move(v));
    }
};

class Parser
{
public:
    explicit Parser(const std::string& src) : m_s(src), m_pos(0) {}

    bool Parse(Value& out)
    {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return true;
    }

private:
    const std::string& m_s;
    size_t m_pos;

    void SkipWs()
    {
        while (m_pos < m_s.size() && std::isspace(static_cast<unsigned char>(m_s[m_pos]))) ++m_pos;
    }

    bool Match(const char* lit)
    {
        size_t i = 0;
        while (lit[i])
        {
            if (m_pos + i >= m_s.size() || m_s[m_pos + i] != lit[i]) return false;
            ++i;
        }
        m_pos += i;
        return true;
    }

    bool ParseValue(Value& out)
    {
        SkipWs();
        if (m_pos >= m_s.size()) return false;
        char c = m_s[m_pos];
        if (c == '{') return ParseObject(out);
        if (c == '[') return ParseArray(out);
        if (c == '"') { std::string s; if (!ParseString(s)) return false; out = Value::Str(s); return true; }
        if (c == 't' && Match("true")) { out = Value::Bool(true); return true; }
        if (c == 'f' && Match("false")) { out = Value::Bool(false); return true; }
        if (c == 'n' && Match("null")) { out = Value::Null(); return true; }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return ParseNumber(out);
        return false;
    }

    bool ParseString(std::string& out)
    {
        if (m_pos >= m_s.size() || m_s[m_pos] != '"') return false;
        ++m_pos;
        out.clear();
        while (m_pos < m_s.size())
        {
            char c = m_s[m_pos++];
            if (c == '"') return true;
            if (c == '\\' && m_pos < m_s.size())
            {
                char e = m_s[m_pos++];
                switch (e)
                {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                default: out.push_back(e); break;
                }
            }
            else
            {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(Value& out)
    {
        size_t start = m_pos;
        if (m_s[m_pos] == '-') ++m_pos;
        while (m_pos < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) ++m_pos;
        if (m_pos < m_s.size() && m_s[m_pos] == '.')
        {
            ++m_pos;
            while (m_pos < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) ++m_pos;
        }
        if (m_pos < m_s.size() && (m_s[m_pos] == 'e' || m_s[m_pos] == 'E'))
        {
            ++m_pos;
            if (m_pos < m_s.size() && (m_s[m_pos] == '+' || m_s[m_pos] == '-')) ++m_pos;
            while (m_pos < m_s.size() && std::isdigit(static_cast<unsigned char>(m_s[m_pos]))) ++m_pos;
        }
        try
        {
            out = Value::Num(std::stod(m_s.substr(start, m_pos - start)));
            return true;
        }
        catch (...) { return false; }
    }

    bool ParseArray(Value& out)
    {
        ++m_pos; // '['
        out = Value::Arr();
        SkipWs();
        if (m_pos < m_s.size() && m_s[m_pos] == ']') { ++m_pos; return true; }
        while (m_pos < m_s.size())
        {
            Value elem;
            if (!ParseValue(elem)) return false;
            out.aVal.push_back(std::move(elem));
            SkipWs();
            if (m_pos < m_s.size() && m_s[m_pos] == ',') { ++m_pos; continue; }
            if (m_pos < m_s.size() && m_s[m_pos] == ']') { ++m_pos; return true; }
            return false;
        }
        return false;
    }

    bool ParseObject(Value& out)
    {
        ++m_pos; // '{'
        out = Value::Obj();
        SkipWs();
        if (m_pos < m_s.size() && m_s[m_pos] == '}') { ++m_pos; return true; }
        while (m_pos < m_s.size())
        {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (m_pos >= m_s.size() || m_s[m_pos] != ':') return false;
            ++m_pos;
            Value val;
            if (!ParseValue(val)) return false;
            out.oVal[key] = std::move(val);
            SkipWs();
            if (m_pos < m_s.size() && m_s[m_pos] == ',') { ++m_pos; continue; }
            if (m_pos < m_s.size() && m_s[m_pos] == '}') { ++m_pos; return true; }
            return false;
        }
        return false;
    }
};

inline bool Parse(const std::string& src, Value& out)
{
    Parser p(src);
    return p.Parse(out);
}

inline void EscapeString(std::ostringstream& os, const std::string& s)
{
    os << '"';
    for (char c : s)
    {
        switch (c)
        {
        case '"': os << "\\\""; break;
        case '\\': os << "\\\\"; break;
        case '\n': os << "\\n"; break;
        case '\r': os << "\\r"; break;
        case '\t': os << "\\t"; break;
        default: os << c; break;
        }
    }
    os << '"';
}

inline void SerializeImpl(std::ostringstream& os, const Value& v)
{
    switch (v.type)
    {
    case Value::Type::Null: os << "null"; break;
    case Value::Type::Bool: os << (v.bVal ? "true" : "false"); break;
    case Value::Type::Number:
        if (!std::isfinite(v.nVal)) os << "0";
        else os << std::setprecision(7) << v.nVal;
        break;
    case Value::Type::String: EscapeString(os, v.sVal); break;
    case Value::Type::Array:
        os << '[';
        for (size_t i = 0; i < v.aVal.size(); ++i)
        {
            if (i > 0) os << ',';
            SerializeImpl(os, v.aVal[i]);
        }
        os << ']';
        break;
    case Value::Type::Object:
        os << '{';
        bool first = true;
        for (const auto& kv : v.oVal)
        {
            if (!first) os << ',';
            first = false;
            EscapeString(os, kv.first);
            os << ':';
            SerializeImpl(os, kv.second);
        }
        os << '}';
        break;
    }
}

inline std::string Serialize(const Value& v)
{
    std::ostringstream os;
    SerializeImpl(os, v);
    return os.str();
}
} // namespace mjson
