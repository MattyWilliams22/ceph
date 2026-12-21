// -*- mode:C++; tab-width:8; c-basic-offset:2; indent-tabs-mode:nil -*-
// vim: ts=8 sw=2 sts=2 expandtab

/*
 * Ceph - scalable distributed file system
 *
 * This is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License version 2.1, as published by the Free Software
 * Foundation.  See file COPYING.
 */

#include "common/cmd_parser/cmd_parser.h"

#include <arpa/inet.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <bitset>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <regex>

#include "json_spirit/json_spirit.h"

using json_spirit::Value;

namespace ceph::cmd_parser {
namespace {

using i128 = __int128;

std::string to_str(i128 v)
{
  if (v == 0) {
    return "0";
  }
  const bool neg = v < 0;
  unsigned __int128 u = neg ? -(unsigned __int128)v : (unsigned __int128)v;
  std::string r;
  while (u) {
    r.insert(r.begin(), char('0' + int(u % 10)));
    u /= 10;
  }
  return neg ? "-" + r : r;
}

Value jint(i128 v)
{
  if (v >= INT64_MIN && v <= INT64_MAX) {
    return Value((int64_t)v);
  }
  if (v > 0 && v <= (i128)UINT64_MAX) {
    return Value((uint64_t)v);
  }
  throw Error(Errc::valid, to_str(v) + " is out of range");
}

bool is_space(char c)
{
  return c == ' ' || (c >= '\t' && c <= '\r');
}

std::string_view strip(std::string_view s)
{
  while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
  while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
  return s;
}

// Python's int(s, base); base 0 means "guess from the prefix".
std::optional<i128> py_int(std::string_view s, int base)
{
  s = strip(s);
  bool neg = false;
  if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
    neg = s[0] == '-';
    s.remove_prefix(1);
  }
  bool prefixed = false;
  if (s.size() >= 2 && s[0] == '0') {
    const char c = s[1] | 0x20;
    const int pb = c == 'x' ? 16 : c == 'o' ? 8 : c == 'b' ? 2 : 0;
    if (pb && (base == 0 || base == pb)) {
      base = pb;
      s.remove_prefix(2);
      prefixed = true;
    }
  }
  if (base == 0) {
    base = 10;
    if (s.size() > 1 && s[0] == '0') {
      // "00" is accepted, "010" is not
      for (char c : s) {
        if (c != '0' && c != '_') return std::nullopt;
      }
    }
  }
  i128 v = 0;
  bool allow_us = prefixed, last_us = false;
  int ndigits = 0;
  for (char c : s) {
    if (c == '_') {
      if (!allow_us) return std::nullopt;
      allow_us = false;
      last_us = true;
      continue;
    }
    int d = 99;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
    else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
    if (d >= base || (v >> 120) != 0) return std::nullopt;
    v = v * base + d;
    allow_us = true;
    last_us = false;
    ++ndigits;
  }
  if (ndigits == 0 || last_us) return std::nullopt;
  return neg ? -v : v;
}

// Python's float(s)
std::optional<double> py_float(std::string_view s)
{
  s = strip(s);
  if (s.empty()) return std::nullopt;
  std::string t;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '_') {
      if (i == 0 || i + 1 >= s.size() ||
          !isdigit((unsigned char)s[i - 1]) ||
          !isdigit((unsigned char)s[i + 1])) {
        return std::nullopt;
      }
      continue;
    }
    t += s[i];
  }
  std::string l = t;
  std::transform(l.begin(), l.end(), l.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  const size_t k = (l[0] == '+' || l[0] == '-') ? 1 : 0;
  const std::string body = l.substr(k);
  if (body.empty()) return std::nullopt;
  if (body != "inf" && body != "infinity" && body != "nan" &&
      body.find_first_not_of("0123456789.e+-") != std::string::npos) {
    return std::nullopt;
  }
  char* end = nullptr;
  const double d = strtod(t.c_str(), &end);
  if (end != t.c_str() + t.size()) return std::nullopt;
  return d;
}

std::string float_repr(double d)
{
  if (std::isnan(d)) return "nan";
  if (std::isinf(d)) return d > 0 ? "inf" : "-inf";
  char buf[64];
  auto r = std::to_chars(buf, buf + sizeof(buf), d);
  std::string s(buf, r.ptr);
  if (s.find_first_of(".e") == std::string::npos) s += ".0";
  return s;
}

std::vector<std::string> split(std::string_view s, char c)
{
  std::vector<std::string> r;
  size_t p = 0;
  while (true) {
    const size_t q = s.find(c, p);
    if (q == std::string_view::npos) {
      r.emplace_back(s.substr(p));
      break;
    }
    r.emplace_back(s.substr(p, q - p));
    p = q + 1;
  }
  return r;
}

std::string join(const std::vector<std::string>& v, std::string_view sep)
{
  std::string r;
  for (size_t i = 0; i < v.size(); ++i) {
    if (i) r += sep;
    r += v[i];
  }
  return r;
}

// "[a, b]" -- repr() of a list of numbers
std::string list_repr(const std::vector<std::string>& v)
{
  return "[" + join(v, ", ") + "]";
}

// repr() of a list of str
std::string str_list_repr(const std::vector<std::string>& v)
{
  std::string r = "[";
  for (size_t i = 0; i < v.size(); ++i) {
    if (i) r += ", ";
    r += "'";
    for (char c : v[i]) {
      if (c == '\\' || c == '\'') r += '\\';
      r += c;
    }
    r += "'";
  }
  return r + "]";
}

std::string json_str(const Value& v)
{
  return json_spirit::write(
    v, json_spirit::raw_utf8 | json_spirit::remove_trailing_zeros);
}

void only_params(std::string_view type, const Params& p,
                 std::initializer_list<std::string_view> ok)
{
  for (auto& [k, v] : p) {
    if (std::find(ok.begin(), ok.end(), k) == ok.end()) {
      throw Error(Errc::type_error,
                  std::string(type) + ".__init__() got an unexpected keyword "
                  "argument '" + k + "'");
    }
  }
}

std::string param_or(const Params& p, std::string_view key,
                     std::string def = {})
{
  for (auto& [k, v] : p) {
    if (k == key) return v;
  }
  return def;
}

Valid mk(Value v)
{
  Valid r;
  r.val = std::move(v);
  return r;
}

Valid mks(const std::string& s)
{
  return mk(Value(s));
}

template <typename T>
std::string num_str(const T& x)
{
  if constexpr (std::is_same_v<T, double>) return float_repr(x);
  else return to_str(x);
}

template <typename T>
void check_range(const std::vector<T>& range, const T& val)
{
  if ((range.size() == 2 && (val < range[0] || val > range[1])) ||
      (range.size() == 1 && val < range[0])) {
    std::vector<std::string> r;
    for (auto& x : range) r.push_back(num_str(x));
    throw Error(Errc::valid,
                num_str(val) + " not in range " + list_repr(r));
  }
}

template <typename T>
std::string range_str(const std::vector<T>& range, const char* name)
{
  std::string r;
  if (range.size() == 1) r = "[" + num_str(range[0]) + "-]";
  if (range.size() == 2) {
    r = "[" + num_str(range[0]) + "-" + num_str(range[1]) + "]";
  }
  return std::string("<") + name + r + ">";
}

// ---------------------------------------------------------------- types

class IntType final : public ArgType {
  std::vector<i128> range_;
 public:
  explicit IntType(const Params& p) {
    only_params("CephInt", p, {"range"});
    const auto r = param_or(p, "range");
    if (!r.empty()) {
      for (auto& x : split(r, '|')) {
        auto v = py_int(x, 10);
        if (!v) {
          throw Error(Errc::value_error,
                      "invalid literal for int() with base 10: '" + x + "'");
        }
        range_.push_back(*v);
      }
    }
  }
  std::string_view name() const override { return "CephInt"; }
  std::string str() const override { return range_str(range_, "int"); }
  Valid valid(const std::string& s, bool) const override {
    auto v = py_int(s, 0);
    if (!v) {
      throw Error(Errc::valid, s + " doesn't represent an int");
    }
    check_range(range_, *v);
    return mk(jint(*v));
  }
};

class FloatType final : public ArgType {
  std::vector<double> range_;
 public:
  explicit FloatType(const Params& p) {
    only_params("CephFloat", p, {"range"});
    const auto r = param_or(p, "range");
    if (!r.empty()) {
      for (auto& x : split(r, '|')) {
        auto v = py_float(x);
        if (!v) {
          throw Error(Errc::value_error,
                      "could not convert string to float: '" + x + "'");
        }
        range_.push_back(*v);
      }
    }
  }
  std::string_view name() const override { return "CephFloat"; }
  std::string str() const override { return range_str(range_, "float"); }
  Valid valid(const std::string& s, bool) const override {
    auto v = py_float(s);
    if (!v) {
      throw Error(Errc::valid, s + " doesn't represent a float");
    }
    check_range(range_, *v);
    return mk(Value(*v));
  }
};

class StringType final : public ArgType {
  std::string goodchars_;
  std::bitset<256> good_;
 public:
  explicit StringType(const Params& p) {
    only_params("CephString", p, {"goodchars"});
    goodchars_ = param_or(p, "goodchars");
    std::regex re;
    try {
      re = std::regex(goodchars_, std::regex::ECMAScript);
    } catch (const std::regex_error&) {
      throw Error(Errc::value_error,
                  "CephString(): \"" + goodchars_ + "\" is not a valid RE");
    }
    // same as Python's string.printable
    static const std::string printable =
      "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
      "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~ \t\n\r\x0b\x0c";
    for (char c : printable) {
      const std::string one(1, c);
      if (std::regex_search(one, re, std::regex_constants::match_continuous)) {
        good_.set((unsigned char)c);
      }
    }
  }
  std::string_view name() const override { return "CephString"; }
  std::string str() const override {
    std::string b;
    if (!goodchars_.empty()) b = "(goodchars " + goodchars_ + ")";
    return "<string" + b + ">";
  }
  Valid valid(const std::string& s, bool) const override {
    std::string bad;
    std::bitset<256> seen;
    for (unsigned char c : s) {
      if (!good_.test(c) && !seen.test(c)) {
        seen.set(c);
        bad += (char)c;
      }
    }
    if (!bad.empty()) {
      throw Error(Errc::format, "invalid chars " + bad + " in " + s);
    }
    return mks(s);
  }
  std::vector<std::string> complete(const std::string& s) const override {
    if (s.empty()) return {};
    return {s};
  }
};

class SocketpathType final : public ArgType {
 public:
  explicit SocketpathType(const Params&) {}
  std::string_view name() const override { return "CephSocketpath"; }
  std::string str() const override { return "<admin-socket-path>"; }
  Valid valid(const std::string& s, bool) const override {
    struct stat st;
    if (::stat(s.c_str(), &st) < 0) {
      // Python raised OSError here, which was never an ArgumentError
      throw Error(Errc::valid, "cannot stat " + s + ": " + strerror(errno));
    }
    if (!S_ISSOCK(st.st_mode)) {
      throw Error(Errc::valid, "socket path " + s + " is not a socket");
    }
    return mks(s);
  }
};

// returns the (possibly stripped) address string; shared by CephIPAddr and
// CephEntityAddr
std::string ip_valid(std::string s)
{
  // The original raises ValueError / IndexError for some malformed input;
  // those are reported as format errors.
  int type = 6;
  std::optional<std::string> p;
  std::string a;
  auto starts = [&](std::string_view pre) {
    return s.compare(0, pre.size(), pre) == 0;
  };
  if (starts("v1:")) {
    s = s.substr(3);
    type = 4;
  } else if (starts("v2:")) {
    s = s.substr(3);
    type = 6;
  } else if (starts("any:")) {
    s = s.substr(4);
    type = 4;
  } else if (starts("[")) {
    type = 6;
  } else if (s.find('.') != std::string::npos) {
    type = 4;
  }
  auto port_num = [](const std::string& str) -> i128 {
    auto v = py_int(str, 10);
    if (!v) {
      throw Error(Errc::format,
                  "invalid literal for int() with base 10: '" + str + "'");
    }
    return *v;
  };
  if (type == 4) {
    const auto port = s.find(':');
    if (port != std::string::npos) {
      a = s.substr(0, port);
      p = s.substr(port + 1);
      if (port_num(*p) > 65535) {
        throw Error(Errc::valid, *p + ": invalid IPv4 port");
      }
    } else {
      a = s;
    }
    unsigned char buf[sizeof(struct in_addr)];
    if (inet_pton(AF_INET, a.c_str(), buf) != 1) {
      throw Error(Errc::valid, a + ": invalid IPv4 address");
    }
  } else {
    if (starts("[")) {
      const auto end = s.find(']');
      if (end == std::string::npos) {
        throw Error(Errc::format, s + " missing terminating ]");
      }
      if (end + 1 >= s.size()) {
        throw Error(Errc::format, "string index out of range");
      }
      if (s[end + 1] == ':') {
        if (end + 2 >= s.size()) {
          throw Error(Errc::format, "string index out of range");
        }
        // sic: the original only keeps one character of the port
        p = std::string(1, s[end + 2]);
      }
      a = s.substr(1, end - 1);
    } else {
      a = s;
    }
    unsigned char buf[sizeof(struct in6_addr)];
    if (inet_pton(AF_INET6, a.c_str(), buf) != 1) {
      throw Error(Errc::valid, s + " not valid IPv6 address");
    }
  }
  if (p && port_num(*p) > 65535) {
    throw Error(Errc::valid, *p + " not a valid port number");
  }
  return s;
}

class IPAddrType final : public ArgType {
 public:
  explicit IPAddrType(const Params&) {}
  std::string_view name() const override { return "CephIPAddr"; }
  std::string str() const override { return "<IPaddr[:port]>"; }
  Valid valid(const std::string& s, bool) const override {
    return mks(ip_valid(s));
  }
};

class EntityAddrType final : public ArgType {
 public:
  explicit EntityAddrType(const Params&) {}
  std::string_view name() const override { return "CephEntityAddr"; }
  std::string str() const override { return "<EntityAddr>"; }
  Valid valid(const std::string& s, bool) const override {
    std::string nonce, ip;
    if (s.find('/') != std::string::npos) {
      auto parts = split(s, '/');
      if (parts.size() != 2) {
        throw Error(Errc::format, "too many values to unpack");
      }
      ip = parts[0];
      nonce = parts[1];
      if (!nonce.empty() && nonce.back() == ']') {
        nonce.pop_back();
        ip += ']';
      }
    } else {
      ip = s;
    }
    ip_valid(ip);
    if (!nonce.empty()) {
      auto n = py_int(nonce, 10);
      if (!n || *n < 0) {
        throw Error(Errc::valid, s + ": invalid entity, nonce " + nonce +
                    " not integer > 0");
      }
    }
    return mks(s);
  }
};

class PoolnameType final : public ArgType {
 public:
  explicit PoolnameType(const Params&) {}
  std::string_view name() const override { return "CephPoolname"; }
  std::string str() const override { return "<poolname>"; }
  Valid valid(const std::string& s, bool) const override { return mks(s); }
};

class ObjectnameType final : public ArgType {
 public:
  explicit ObjectnameType(const Params&) {}
  std::string_view name() const override { return "CephObjectname"; }
  std::string str() const override { return "<objectname>"; }
  Valid valid(const std::string& s, bool) const override { return mks(s); }
};

class PgidType final : public ArgType {
 public:
  explicit PgidType(const Params&) {}
  std::string_view name() const override { return "CephPgid"; }
  std::string str() const override { return "<pgid>"; }
  Valid valid(const std::string& s, bool) const override {
    const auto dot = s.find('.');
    if (dot == std::string::npos) {
      throw Error(Errc::format, "pgid has no .");
    }
    const auto poolid_s = s.substr(0, dot);
    const auto pgnum_s = s.substr(dot + 1);
    auto poolid = py_int(poolid_s, 10);
    if (!poolid) {
      throw Error(Errc::format, "pool " + poolid_s + " not integer");
    }
    if (*poolid < 0) {
      throw Error(Errc::format, "pool " + to_str(*poolid) + " < 0");
    }
    if (!py_int(pgnum_s, 16)) {
      throw Error(Errc::format, "pgnum " + pgnum_s + " not hex integer");
    }
    return mks(s);
  }
};

class NameType final : public ArgType {
 public:
  explicit NameType(const Params& p) { only_params("CephName", p, {}); }
  std::string_view name() const override { return "CephName"; }
  std::string str() const override { return "<name (type.id)>"; }
  Valid valid(const std::string& s, bool) const override {
    Valid r = mks(s);
    if (s == "*") {
      return r;
    }
    if (s == "mgr" || s == "mon") {
      r.nametype = s;
      return r;
    }
    const auto dot = s.find('.');
    if (dot == std::string::npos) {
      throw Error(Errc::format, "CephName: no . in " + s);
    }
    const auto t = s.substr(0, dot);
    const auto i = s.substr(dot + 1);
    if (t != "osd" && t != "mon" && t != "client" && t != "mds" &&
        t != "mgr") {
      throw Error(Errc::valid, "unknown type " + t);
    }
    if (t == "osd" && i != "*" && !py_int(i, 10)) {
      throw Error(Errc::format, "osd id " + i + " not integer");
    }
    r.nametype = t;
    r.nameid = i;
    return r;
  }
};

class OsdNameType final : public ArgType {
 public:
  explicit OsdNameType(const Params& p) { only_params("CephOsdName", p, {}); }
  std::string_view name() const override { return "CephOsdName"; }
  std::string str() const override { return "<osdname (id|osd.id)>"; }
  Valid valid(const std::string& s, bool) const override {
    if (s == "*") {
      return mks(s);
    }
    std::string t = "osd", i = s;
    const auto dot = s.find('.');
    if (dot != std::string::npos) {
      t = s.substr(0, dot);
      i = s.substr(dot + 1);
      if (t != "osd") {
        throw Error(Errc::valid, "unknown type " + t);
      }
    }
    auto v = py_int(i, 10);
    if (!v) {
      throw Error(Errc::format, "osd id " + i + " not integer");
    }
    if (*v < 0) {
      throw Error(Errc::format, "osd id " + to_str(*v) + " is less than 0");
    }
    Valid r = mk(jint(*v));
    r.nametype = t;
    r.nameid = to_str(*v);
    return r;
  }
};

class ChoicesType final : public ArgType {
  std::vector<std::string> strings_;
 public:
  explicit ChoicesType(const Params& p) {
    strings_ = split(param_or(p, "strings"), '|');
  }
  std::string_view name() const override { return "CephChoices"; }
  std::string str() const override { return join(strings_, "|"); }
  size_t choice_count() const override { return strings_.size(); }
  Valid valid(const std::string& s, bool partial) const override {
    if (!partial) {
      if (std::find(strings_.begin(), strings_.end(), s) == strings_.end()) {
        throw Error(Errc::valid, s + " not in " + str());
      }
      return mks(s);
    }
    for (auto& t : strings_) {
      if (t.compare(0, s.size(), s) == 0) {
        return mks(s);
      }
    }
    throw Error(Errc::valid, s + " not in " + str());
  }
  std::vector<std::string> complete(const std::string& s) const override {
    std::vector<std::string> r;
    for (auto& t : strings_) {
      if (t.compare(0, s.size(), s) == 0) r.push_back(t);
    }
    return r;
  }
};

class BoolType final : public ArgType {
 public:
  explicit BoolType(const Params&) {}
  std::string_view name() const override { return "CephBool"; }
  std::string str() const override { return "<bool>"; }
  Valid valid(const std::string& s, bool) const override {
    std::string l = s;
    std::transform(l.begin(), l.end(), l.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if (l == "true" || l == "1") return mk(Value(true));
    if (l == "false" || l == "0") return mk(Value(false));
    throw Error(Errc::valid, s + " not one of 'true', 'false'");
  }
};

std::string abspath(const std::string& path)
{
  std::string p = path;
  if (p.empty() || p[0] != '/') {
    char cwd[PATH_MAX];
    p = std::string(getcwd(cwd, sizeof(cwd)) ? cwd : "") + "/" + p;
  }
  std::vector<std::string> out;
  for (auto& part : split(p, '/')) {
    if (part.empty() || part == ".") continue;
    if (part == "..") {
      if (!out.empty()) out.pop_back();
      continue;
    }
    out.push_back(part);
  }
  return "/" + join(out, "/");
}

class FilepathType final : public ArgType {
 public:
  explicit FilepathType(const Params&) {}
  std::string_view name() const override { return "CephFilepath"; }
  std::string str() const override { return "<outfilename>"; }
  Valid valid(const std::string& s0, bool) const override {
    const auto s = abspath(s0);
    if (::access(s.c_str(), R_OK) != 0) {
      struct stat st;
      if (::stat(s.c_str(), &st) == 0) {
        if (!S_ISREG(st.st_mode)) {
          throw Error(Errc::valid, s + " is not file");
        }
        if (::access(s.c_str(), W_OK) != 0) {
          throw Error(Errc::valid, s + " is not writable");
        }
      } else {
        auto dirname = s.substr(0, s.rfind('/'));
        if (dirname.empty()) dirname = "/";
        if (::access(dirname.c_str(), W_OK) != 0) {
          throw Error(Errc::valid, "cannot create file in " + dirname);
        }
      }
    }
    return mks(s);
  }
};

class FragmentType final : public ArgType {
 public:
  explicit FragmentType(const Params&) {}
  std::string_view name() const override { return "CephFragment"; }
  std::string str() const override { return "<CephFS fragment ID (0xvvv/bbb)>"; }
  Valid valid(const std::string& s, bool) const override {
    if (s.find('/') == std::string::npos) {
      throw Error(Errc::format, s + ": no /");
    }
    auto parts = split(s, '/');
    if (parts.size() != 2) {
      throw Error(Errc::format, "too many values to unpack");
    }
    const auto& val = parts[0];
    const auto& bits = parts[1];
    if (val.compare(0, 2, "0x") != 0) {
      throw Error(Errc::format, val + " not a hex integer");
    }
    // sic: int(val) is base 10, so a "0x" prefixed value never converts
    if (!py_int(val, 10)) {
      throw Error(Errc::format, "can't convert " + val + " to integer");
    }
    if (!py_int(bits, 10)) {
      throw Error(Errc::format, "can't convert " + bits + " to integer");
    }
    return mks(s);
  }
};

class UUIDType final : public ArgType {
 public:
  explicit UUIDType(const Params&) {}
  std::string_view name() const override { return "CephUUID"; }
  std::string str() const override { return "<uuid>"; }
  Valid valid(const std::string& s, bool) const override {
    auto replace_all = [](std::string h, const std::string& from) {
      for (size_t p; (p = h.find(from)) != std::string::npos;) {
        h.erase(p, from.size());
      }
      return h;
    };
    auto hex = replace_all(replace_all(s, "urn:"), "uuid:");
    while (!hex.empty() && (hex.front() == '{' || hex.front() == '}')) {
      hex.erase(hex.begin());
    }
    while (!hex.empty() && (hex.back() == '{' || hex.back() == '}')) {
      hex.pop_back();
    }
    hex = replace_all(hex, "-");
    if (hex.size() != 32 || !py_int(hex, 16)) {
      throw Error(Errc::format,
                  "invalid UUID " + s + ": badly formed hexadecimal UUID string");
    }
    return mks(s);
  }
};

class PrefixType final : public ArgType {
  std::string prefix_;
 public:
  explicit PrefixType(const Params& p) {
    only_params("CephPrefix", p, {"prefix"});
    prefix_ = param_or(p, "prefix");
  }
  std::string_view name() const override { return "CephPrefix"; }
  std::string str() const override { return prefix_; }
  Valid valid(const std::string& s, bool partial) const override {
    if (partial) {
      if (prefix_.compare(0, s.size(), s) == 0) {
        return mks(s);
      }
    } else if (s == prefix_) {
      return mks(s);
    }
    throw Error(Errc::prefix, "no match for " + s);
  }
  std::vector<std::string> complete(const std::string& s) const override {
    if (prefix_.compare(0, s.size(), s) == 0) {
      auto r = prefix_;
      while (!r.empty() && r.back() == ' ') r.pop_back();
      return {r};
    }
    return {};
  }
};

template <typename T>
std::shared_ptr<const ArgType> make(const Params& p)
{
  return std::make_shared<T>(p);
}

} // namespace

std::shared_ptr<const ArgType> make_type(std::string_view name,
                                         const Params& params)
{
  using Factory = std::shared_ptr<const ArgType> (*)(const Params&);
  static const std::map<std::string, Factory, std::less<>> types = {
    {"CephInt", make<IntType>},
    {"CephFloat", make<FloatType>},
    {"CephString", make<StringType>},
    {"CephSocketpath", make<SocketpathType>},
    {"CephIPAddr", make<IPAddrType>},
    {"CephEntityAddr", make<EntityAddrType>},
    {"CephPoolname", make<PoolnameType>},
    {"CephObjectname", make<ObjectnameType>},
    {"CephPgid", make<PgidType>},
    {"CephName", make<NameType>},
    {"CephOsdName", make<OsdNameType>},
    {"CephChoices", make<ChoicesType>},
    {"CephBool", make<BoolType>},
    {"CephFilepath", make<FilepathType>},
    {"CephFragment", make<FragmentType>},
    {"CephUUID", make<UUIDType>},
    {"CephPrefix", make<PrefixType>},
  };
  auto i = types.find(name);
  if (i == types.end()) {
    throw Error(Errc::json_format, "unknown type " + std::string(name));
  }
  return i->second(params);
}

TypeValidResult type_valid(std::string_view type_name, const Params& params,
                           const std::string& word, bool partial)
{
  auto t = make_type(type_name, params);
  auto v = t->valid(word, partial);
  return {json_str(v.val), v.nametype, v.nameid};
}

//@@PART2@@
