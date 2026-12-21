/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "FS_Value.h"

#include <cmath>
#include <cstdio>
#include <cerrno>
#include <cstdlib>

namespace fanatic::save {

static const Value kNull;

const std::string &Value::empty_string()
{
  static const std::string e;
  return e;
}

double Value::as_double(double def) const
{
  if (type_ == Type::Number) return n_;
  if (type_ == Type::Int) return (double)i_;
  return def;
}

int64_t Value::as_int(int64_t def) const
{
  if (type_ == Type::Int) return i_;
  if (type_ == Type::Number && std::isfinite(n_) && std::fabs(n_) < 9.2e18) return (int64_t)n_;
  return def;
}

bool Value::set(const std::string &key, Value v)
{
  if (type_ == Type::Null) type_ = Type::Object;
  if (type_ != Type::Object) return false;
  o_[key] = std::move(v);
  return true;
}

const Value &Value::get(const std::string &key) const
{
  if (type_ == Type::Object) {
    auto it = o_.find(key);
    if (it != o_.end()) return it->second;
  }
  return kNull;
}

bool Value::erase(const std::string &key) { return type_ == Type::Object && o_.erase(key) > 0; }

bool Value::push(Value v)
{
  if (type_ == Type::Null) type_ = Type::Array;
  if (type_ != Type::Array) return false;
  a_.push_back(std::move(v));
  return true;
}

const Value &Value::at(size_t i) const { return (type_ == Type::Array && i < a_.size()) ? a_[i] : kNull; }

bool Value::operator==(const Value &o) const
{
  if (type_ != o.type_) {
    if (is_number() && o.is_number()) return as_double() == o.as_double();
    return false;
  }
  switch (type_) {
    case Type::Null: return true;
    case Type::Bool: return b_ == o.b_;
    case Type::Int: return i_ == o.i_;
    case Type::Number: return n_ == o.n_;
    case Type::String: return s_ == o.s_;
    case Type::Array: return a_ == o.a_;
    case Type::Object: return o_ == o.o_;
  }
  return false;
}

/* ------------------------------------------------------------ Serialização */

static void write_string(const std::string &s, std::string &out)
{
  out += '"';
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char b[8];
          std::snprintf(b, sizeof b, "\\u%04x", c);
          out += b;
        }
        else {
          out += (char)c; /* UTF-8 passa direto */
        }
    }
  }
  out += '"';
}

void Value::write(std::string &out) const
{
  switch (type_) {
    case Type::Null: out += "null"; break;
    case Type::Bool: out += b_ ? "true" : "false"; break;
    case Type::Int: out += std::to_string(i_); break;
    case Type::Number: {
      if (!std::isfinite(n_)) {
        out += "null";
        break;
      }
      char b[40];
      std::snprintf(b, sizeof b, "%.17g", n_);
      std::string t = b;
      /* garante que releia como número (não inteiro) para preservar o tipo */
      if (t.find_first_of(".eE") == std::string::npos) t += ".0";
      out += t;
      break;
    }
    case Type::String: write_string(s_, out); break;
    case Type::Array: {
      out += '[';
      for (size_t i = 0; i < a_.size(); i++) {
        if (i) out += ',';
        a_[i].write(out);
      }
      out += ']';
      break;
    }
    case Type::Object: {
      out += '{';
      bool first = true;
      for (const auto &kv : o_) {
        if (!first) out += ',';
        first = false;
        write_string(kv.first, out);
        out += ':';
        kv.second.write(out);
      }
      out += '}';
      break;
    }
  }
}

std::string Value::to_json() const
{
  std::string s;
  write(s);
  return s;
}

/* ------------------------------------------------------------------ Parser */

namespace {
struct Parser {
  const std::string &t;
  size_t p = 0;
  std::string err;
  explicit Parser(const std::string &s) : t(s) {}

  bool fail(const char *m)
  {
    if (err.empty()) err = std::string(m) + " (posição " + std::to_string(p) + ")";
    return false;
  }
  void ws()
  {
    while (p < t.size() && (t[p] == ' ' || t[p] == '\n' || t[p] == '\r' || t[p] == '\t')) p++;
  }
  bool lit(const char *w)
  {
    size_t n = std::char_traits<char>::length(w);
    if (t.compare(p, n, w) == 0) {
      p += n;
      return true;
    }
    return false;
  }
  static void utf8(unsigned cp, std::string &o)
  {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) {
      o += (char)(0xC0 | (cp >> 6));
      o += (char)(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000) {
      o += (char)(0xE0 | (cp >> 12));
      o += (char)(0x80 | ((cp >> 6) & 0x3F));
      o += (char)(0x80 | (cp & 0x3F));
    }
    else {
      o += (char)(0xF0 | (cp >> 18));
      o += (char)(0x80 | ((cp >> 12) & 0x3F));
      o += (char)(0x80 | ((cp >> 6) & 0x3F));
      o += (char)(0x80 | (cp & 0x3F));
    }
  }
  bool hex4(unsigned *v)
  {
    if (p + 4 > t.size()) return false;
    unsigned r = 0;
    for (int i = 0; i < 4; i++) {
      char c = t[p + i];
      r <<= 4;
      if (c >= '0' && c <= '9') r |= c - '0';
      else if (c >= 'a' && c <= 'f') r |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') r |= c - 'A' + 10;
      else return false;
    }
    p += 4;
    *v = r;
    return true;
  }
  bool str(std::string *o)
  {
    if (p >= t.size() || t[p] != '"') return fail("esperava texto");
    p++;
    o->clear();
    while (p < t.size()) {
      unsigned char c = t[p++];
      if (c == '"') return true;
      if (c < 0x20) return fail("caractere de controle em texto");
      if (c != '\\') {
        *o += (char)c;
        continue;
      }
      if (p >= t.size()) break;
      char e = t[p++];
      switch (e) {
        case '"': *o += '"'; break;
        case '\\': *o += '\\'; break;
        case '/': *o += '/'; break;
        case 'n': *o += '\n'; break;
        case 'r': *o += '\r'; break;
        case 't': *o += '\t'; break;
        case 'b': *o += '\b'; break;
        case 'f': *o += '\f'; break;
        case 'u': {
          unsigned cp;
          if (!hex4(&cp)) return fail("\\u inválido");
          if (cp >= 0xD800 && cp < 0xDC00) {
            unsigned lo;
            if (t.compare(p, 2, "\\u") == 0) {
              p += 2;
              if (!hex4(&lo) || lo < 0xDC00 || lo > 0xDFFF) return fail("par substituto inválido");
              cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            }
            else return fail("par substituto incompleto");
          }
          else if (cp >= 0xDC00 && cp <= 0xDFFF) return fail("par substituto inválido");
          utf8(cp, *o);
          break;
        }
        default: return fail("escape inválido");
      }
    }
    return fail("texto não terminado");
  }
  bool num(Value *v)
  {
    size_t s = p;
    bool fl = false;
    if (p < t.size() && t[p] == '-') p++;
    size_t d = p;
    while (p < t.size() && t[p] >= '0' && t[p] <= '9') p++;
    if (p == d) return fail("número inválido");
    if (p < t.size() && t[p] == '.') {
      fl = true;
      p++;
      size_t f = p;
      while (p < t.size() && t[p] >= '0' && t[p] <= '9') p++;
      if (p == f) return fail("número inválido");
    }
    if (p < t.size() && (t[p] == 'e' || t[p] == 'E')) {
      fl = true;
      p++;
      if (p < t.size() && (t[p] == '+' || t[p] == '-')) p++;
      size_t f = p;
      while (p < t.size() && t[p] >= '0' && t[p] <= '9') p++;
      if (p == f) return fail("número inválido");
    }
    std::string n = t.substr(s, p - s);
    if (!fl) {
      errno = 0;
      char *end;
      long long x = std::strtoll(n.c_str(), &end, 10);
      if (errno == 0) {
        *v = Value((long long)x);
        return true;
      }
    }
    *v = Value(std::strtod(n.c_str(), nullptr));
    return true;
  }
  bool val(Value *v, int depth)
  {
    if (depth > 64) return fail("profundidade excedida");
    ws();
    if (p >= t.size()) return fail("fim inesperado");
    char c = t[p];
    if (c == '{') {
      p++;
      *v = Value::object();
      ws();
      if (p < t.size() && t[p] == '}') {
        p++;
        return true;
      }
      while (true) {
        ws();
        std::string k;
        if (!str(&k)) return false;
        ws();
        if (p >= t.size() || t[p] != ':') return fail("esperava ':'");
        p++;
        Value x;
        if (!val(&x, depth + 1)) return false;
        v->set(k, std::move(x));
        ws();
        if (p < t.size() && t[p] == ',') {
          p++;
          continue;
        }
        if (p < t.size() && t[p] == '}') {
          p++;
          return true;
        }
        return fail("esperava ',' ou '}'");
      }
    }
    if (c == '[') {
      p++;
      *v = Value::array();
      ws();
      if (p < t.size() && t[p] == ']') {
        p++;
        return true;
      }
      while (true) {
        Value x;
        if (!val(&x, depth + 1)) return false;
        v->push(std::move(x));
        ws();
        if (p < t.size() && t[p] == ',') {
          p++;
          continue;
        }
        if (p < t.size() && t[p] == ']') {
          p++;
          return true;
        }
        return fail("esperava ',' ou ']'");
      }
    }
    if (c == '"') {
      std::string s;
      if (!str(&s)) return false;
      *v = Value(std::move(s));
      return true;
    }
    if (lit("true")) { *v = Value(true); return true; }
    if (lit("false")) { *v = Value(false); return true; }
    if (lit("null")) { *v = Value(); return true; }
    return num(v);
  }
};
}  // namespace

bool Value::parse(const std::string &text, Value *out, std::string *error)
{
  Parser ps(text);
  Value v;
  bool ok = ps.val(&v, 0);
  if (ok) {
    ps.ws();
    if (ps.p != text.size()) ok = ps.fail("texto extra após o valor");
  }
  if (!ok) {
    if (error) *error = ps.err;
    return false;
  }
  if (out) *out = std::move(v);
  return true;
}

}  // namespace fanatic::save
