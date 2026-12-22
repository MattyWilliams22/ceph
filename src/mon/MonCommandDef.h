// -*- mode:C++; tab-width:8; c-basic-offset:2; indent-tabs-mode:nil -*-
// vim: ts=8 sw=2 sts=2 expandtab

/*
 * Ceph - scalable distributed file system
 *
 * Copyright (C) 2026 IBM
 *
 * This is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License version 2.1, as published by the Free Software
 * Foundation.  See file COPYING.
 */

#pragma once

/*
 * Machinery for typed monitor command definitions.
 *
 * A definition is a struct with
 *     static constexpr std::string_view cmdstring, prefix, help, module, perm;
 *     static constexpr uint64_t flags;
 *     struct Request : RequestBase<Request, Definition> { ...members... };
 * followed by
 *     BOOST_DESCRIBE_STRUCT(Definition::Request, (), (member1, member2, ...))
 *
 * RequestBase walks the described members and writes the JSON a command
 * line client would send.  The rules follow what ceph_argparse.py produces:
 *
 *   required argument   plain member                 always written
 *   req=false           std::optional<T> x{};        omitted when empty
 *   n=N / n=<k>         std::vector<T>               JSON array, omitted when empty
 *   CephInt/OsdName     int64_t (or another integer type)
 *   CephFloat           double                       always written with a '.' or 'e'
 *   CephBool            bool
 *   everything else     std::string
 *
 * A member whose name is a C++ keyword gets one trailing underscore, which
 * is dropped from the JSON key: `class_` is sent as "class".
 *
 * This header must not include any monitor header, so tests and tools can
 * use it without linking the mon library.
 */

#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <boost/describe.hpp>
#include <boost/mp11.hpp>

#include "common/Formatter.h"
#include "common/JSONFormatter.h"
#include "include/buffer.h"

namespace ceph::mon::cmd {

/// The JSON kind a member produces.  Used by tests to compare a Request
/// with its signature.
enum class Kind { string, integer, floating, boolean };

namespace detail {

template <class T>
constexpr Kind kind_of()
{
  if constexpr (std::is_same_v<T, bool>) {
    return Kind::boolean;
  } else if constexpr (std::is_integral_v<T>) {
    return Kind::integer;
  } else if constexpr (std::is_floating_point_v<T>) {
    return Kind::floating;
  } else {
    static_assert(std::is_same_v<T, std::string>,
                  "a Request member must be a string, a bool, a number, or "
                  "an optional or vector of those");
    return Kind::string;
  }
}

} // namespace detail

/// What a Request member type means for the signature.
template <class T>
struct FieldTraits {
  using value_type = T;
  static constexpr bool optional = false;
  static constexpr bool repeated = false;
  static constexpr Kind kind = detail::kind_of<T>();
};

template <class T>
struct FieldTraits<std::vector<T>> {
  using value_type = T;
  static constexpr bool optional = false;
  static constexpr bool repeated = true;
  static constexpr Kind kind = detail::kind_of<T>();
};

template <class T>
struct FieldTraits<std::optional<T>> : FieldTraits<T> {
  static constexpr bool optional = true;
};

/// The JSON key of a member: its name without one trailing underscore.
constexpr std::string_view json_key(std::string_view member_name)
{
  if (!member_name.empty() && member_name.back() == '_') {
    member_name.remove_suffix(1);
  }
  return member_name;
}

namespace detail {

// JSONFormatter::dump_float() prints 1.0 as "1", and cmdmap_from_json()
// reads "1" as an integer, so cmd_getval<double>() would throw for it.
// Python's json module writes 1.0, so do the same.
inline void dump_double(ceph::Formatter* f, std::string_view name, double d)
{
  if (!std::isfinite(d)) {
    f->dump_float(name, d);
    return;
  }
  char buf[64];
  auto res = std::to_chars(buf, buf + sizeof(buf) - 3, d);
  std::string s(buf, res.ptr);
  if (s.find_first_of(".eE") == std::string::npos) {
    s += ".0";
  }
  f->dump_format_unquoted(name, "%s", s.c_str());
}

template <class T>
void dump_scalar(ceph::Formatter* f, std::string_view name, const T& v)
{
  if constexpr (std::is_same_v<T, bool>) {
    f->dump_bool(name, v);
  } else if constexpr (std::is_integral_v<T>) {
    f->dump_int(name, static_cast<int64_t>(v));
  } else if constexpr (std::is_floating_point_v<T>) {
    dump_double(f, name, static_cast<double>(v));
  } else {
    f->dump_string(name, v);
  }
}

template <class T>
void dump_field(ceph::Formatter* f, std::string_view name, const T& v)
{
  if constexpr (FieldTraits<T>::optional) {
    if (v) {
      dump_field(f, name, *v);
    }
  } else if constexpr (FieldTraits<T>::repeated) {
    // Python never sends an empty list: the key is simply absent.
    if (!v.empty()) {
      f->open_array_section(name);
      for (const auto& e : v) {
        dump_scalar(f, "", e);
      }
      f->close_section();
    }
  } else {
    dump_scalar(f, name, v);
  }
}

template <class Req>
std::string to_json_impl(const Req& req, std::string_view format)
{
  ceph::JSONFormatter f(false);
  f.open_object_section("");
  req.dump(&f);
  if (!format.empty()) {
    f.dump_string("format", format);
  }
  f.close_section();
  std::ostringstream os;
  f.flush(os);
  return os.str();
}

} // namespace detail

/**
 * Base of every definition's Request.  R is the Request type itself and D the
 * definition that owns it (D may still be incomplete here; it is only used
 * inside member functions).
 */
template <class R, class D>
struct RequestBase {
  void dump(ceph::Formatter* f) const
  {
    f->dump_string("prefix", D::prefix);
    const R& r = static_cast<const R&>(*this);
    boost::mp11::mp_for_each<
      boost::describe::describe_members<R, boost::describe::mod_public>>(
      [&](auto m) {
        detail::dump_field(f, json_key(m.name), r.*m.pointer);
      });
  }

  /// `format` is the value of the key ceph.in adds for --format.  Pass an
  /// empty string to leave it out (plain text output).
  std::string to_json(std::string_view format = {}) const
  {
    return detail::to_json_impl(*this, format);
  }
};

/**
 * Escape hatch for a command that has no definition yet.  Values keep their
 * JSON type: a number sent as a string would make cmd_getval<T> throw.
 *
 *   Raw{"osd pool create", {{"pool", "p"}, {"pg_num", 8}, {"bulk", true}}}
 */
struct Raw {
  using Value = std::variant<std::string, bool, int64_t, double,
                             std::vector<std::string>, std::vector<int64_t>>;

  std::string prefix;
  std::vector<std::pair<std::string, Value>> args;

  void dump(ceph::Formatter* f) const
  {
    f->dump_string("prefix", prefix);
    for (const auto& [name, value] : args) {
      std::visit([&](const auto& v) { detail::dump_field(f, name, v); }, value);
    }
  }

  std::string to_json(std::string_view format = {}) const
  {
    return detail::to_json_impl(*this, format);
  }
};

/// One described member of a Request, as seen by the signature tests.
struct FieldInfo {
  std::string name;      // JSON key (member name without a trailing '_')
  Kind kind;
  bool optional;         // std::optional<T>
  bool repeated;         // std::vector<T>
};

/// The members of Request type R, in the order of its BOOST_DESCRIBE_STRUCT list.
template <class R>
std::vector<FieldInfo> fields_of()
{
  std::vector<FieldInfo> out;
  boost::mp11::mp_for_each<
    boost::describe::describe_members<R, boost::describe::mod_public>>(
    [&](auto m) {
      using T = std::remove_cvref_t<
        decltype(std::declval<const R&>().*m.pointer)>;
      out.push_back({std::string(json_key(m.name)), FieldTraits<T>::kind,
                     FieldTraits<T>::optional, FieldTraits<T>::repeated});
    });
  return out;
}

/// What run() reports: the signed mon_command() return value, the output
/// buffer and the status text ('outs').
struct RunResult {
  int rc = 0;
  std::string out;
  std::string status;

  bool ok() const { return rc == 0; }
  explicit operator bool() const { return ok(); }
};

/**
 * Send a request through a cluster handle that has librados::Rados'
 * mon_command(std::string&&, bufferlist&&, bufferlist*, std::string*).
 * Cluster is a template parameter so this header does not need librados.
 * Pass format=nullptr for plain text output.
 */
template <class Cluster, class Req>
RunResult run(Cluster& cluster, const Req& req, const char* format = "json")
{
  RunResult r;
  ceph::buffer::list outbl;
  r.rc = cluster.mon_command(req.to_json(format ? format : ""),
                             ceph::buffer::list{}, &outbl, &r.status);
  r.out = outbl.to_str();
  return r;
}

} // namespace ceph::mon::cmd
