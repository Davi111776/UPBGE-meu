/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Value: dado dinâmico (null, bool, inteiro, número, texto, lista, objeto) com
 * serialização JSON compacta. É o "formato de dados do jogo" do Save System: o
 * desenvolvedor monta um Value com o que quiser salvar.
 * Limites: profundidade máxima 64; NaN/Inf viram null; inteiros usam 64 bits.
 */

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace fanatic::save {

class Value {
 public:
  enum class Type : unsigned char { Null, Bool, Int, Number, String, Array, Object };

  Value() = default;
  Value(bool v) : type_(Type::Bool), b_(v) {}
  Value(int v) : type_(Type::Int), i_(v) {}
  Value(long v) : type_(Type::Int), i_(v) {}
  Value(long long v) : type_(Type::Int), i_(v) {}
  Value(unsigned v) : type_(Type::Int), i_(v) {}
  Value(double v) : type_(Type::Number), n_(v) {}
  Value(float v) : type_(Type::Number), n_(v) {}
  Value(const char *v) : type_(Type::String), s_(v ? v : "") {}
  Value(std::string v) : type_(Type::String), s_(std::move(v)) {}

  static Value array() { Value v; v.type_ = Type::Array; return v; }
  static Value object() { Value v; v.type_ = Type::Object; return v; }

  Type type() const { return type_; }
  bool is_null() const { return type_ == Type::Null; }
  bool is_bool() const { return type_ == Type::Bool; }
  bool is_number() const { return type_ == Type::Int || type_ == Type::Number; }
  bool is_string() const { return type_ == Type::String; }
  bool is_array() const { return type_ == Type::Array; }
  bool is_object() const { return type_ == Type::Object; }

  /* Leitura tolerante: devolve `def` se o tipo não bate. */
  bool as_bool(bool def = false) const { return type_ == Type::Bool ? b_ : def; }
  double as_double(double def = 0) const;
  int64_t as_int(int64_t def = 0) const;
  const std::string &as_string() const { return type_ == Type::String ? s_ : empty_string(); }
  std::string as_string_or(const std::string &def) const { return type_ == Type::String ? s_ : def; }

  /* Objeto. `set` converte Null em objeto; em outros tipos não faz nada (false). */
  bool set(const std::string &key, Value v);
  bool has(const std::string &key) const { return type_ == Type::Object && o_.count(key) != 0; }
  /** Nunca nulo: devolve um Null estático se a chave não existe. */
  const Value &get(const std::string &key) const;
  bool erase(const std::string &key);
  const std::map<std::string, Value> &items() const { return o_; }

  /* Lista. `push` converte Null em lista. */
  bool push(Value v);
  size_t size() const { return type_ == Type::Array ? a_.size() : type_ == Type::Object ? o_.size() : 0; }
  const Value &at(size_t i) const;
  const std::vector<Value> &elements() const { return a_; }

  bool operator==(const Value &o) const;
  bool operator!=(const Value &o) const { return !(*this == o); }

  std::string to_json() const;
  /** false + mensagem (com posição) se o texto não for JSON válido. `out` só muda em sucesso. */
  static bool parse(const std::string &text, Value *out, std::string *error = nullptr);

 private:
  static const std::string &empty_string();
  void write(std::string &out) const;

  Type type_ = Type::Null;
  bool b_ = false;
  int64_t i_ = 0;
  double n_ = 0;
  std::string s_;
  std::vector<Value> a_;
  std::map<std::string, Value> o_;
};

}  // namespace fanatic::save
