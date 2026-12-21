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

/*
 * C++ port of the command-description parser that used to live in
 * src/pybind/ceph_argparse.py.
 *
 * A "command table" is the JSON document returned by the
 * get_command_descriptions command of a Ceph daemon.  Each entry has a
 * signature (an array of argument descriptors), help text, flags and so
 * on.  This library parses those descriptions and validates a list of
 * words against them, producing the JSON command that the daemons expect.
 *
 * The behaviour (including error texts) intentionally mirrors the
 * original Python implementation.
 */

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "json_spirit/json_spirit_value.h"

namespace ceph::cmd_parser {

// Flags are from MonCommand.h
namespace flag {
constexpr uint64_t NOFORWARD = (1 << 0);
constexpr uint64_t OBSOLETE = (1 << 1);
constexpr uint64_t DEPRECATED = (1 << 2);
constexpr uint64_t MGR = (1 << 3);
constexpr uint64_t POLL = (1 << 4);
constexpr uint64_t HIDDEN = (1 << 5);
} // namespace flag

// The numeric values are part of the librados C API (RADOS_CMD_ERR_*).
enum class Errc : int {
  argument = 1,     // ArgumentError: something wrong with arguments
  number = 2,       // ArgumentNumber: wrong number of a repeated argument
  format = 3,       // ArgumentFormat: argument value has wrong format
  missing = 4,      // ArgumentMissing: argument value missing in a command
  valid = 5,        // ArgumentValid: otherwise invalid value
  too_few = 6,      // ArgumentTooFew: fewer arguments than descriptors
  prefix = 7,       // ArgumentPrefix: mismatched prefix
  json_format = 8,  // syntactic or semantic issue with the descriptors
  json_decode = 9,  // descriptors are not valid JSON
  type_error = 10,  // bad keyword for an argument type (Python TypeError)
  value_error = 11, // bad value for an argument type parameter
  assertion = 12,   // internal consistency failure
};

class Error : public std::runtime_error {
 public:
  Error(Errc code, const std::string& what)
    : std::runtime_error(what), code_(code) {}
  Errc code() const { return code_; }
  // true for the Argument* family; those are the "soft" errors that
  // validation uses to decide whether a command matches
  bool is_argument_error() const {
    return code_ >= Errc::argument && code_ <= Errc::prefix;
  }
 private:
  Errc code_;
};

using Params = std::vector<std::pair<std::string, std::string>>;

struct Valid {
  json_spirit::Value val;
  // set by CephName and CephOsdName
  std::optional<std::string> nametype;
  std::optional<std::string> nameid;
};

// One argument type (CephInt, CephString, ...).  Instances are immutable.
class ArgType {
 public:
  virtual ~ArgType() = default;
  virtual std::string_view name() const = 0;
  // like __str__ in the Python implementation, used in help output
  virtual std::string str() const = 0;
  // throws Error (an Argument* code) if s is not acceptable
  virtual Valid valid(const std::string& s, bool partial) const = 0;
  virtual std::vector<std::string> complete(const std::string&) const {
    return {};
  }
  // number of alternatives for CephChoices, 0 for every other type
  virtual size_t choice_count() const { return 0; }
};

// throws Error(json_format) for an unknown type name and
// Error(type_error / value_error) for bad parameters
std::shared_ptr<const ArgType> make_type(std::string_view name,
                                         const Params& params);

struct TypeValidResult {
  std::string json;                    // JSON encoding of the validated value
  std::optional<std::string> nametype; // CephName / CephOsdName only
  std::optional<std::string> nameid;
};

// Validate a single word against a type.  Used by language bindings that
// expose the Ceph* types directly.  Throws Error.
TypeValidResult type_valid(std::string_view type_name, const Params& params,
                           const std::string& word, bool partial);

// One argument descriptor of a command signature.
class ArgDesc {
 public:
  std::shared_ptr<const ArgType> type;
  Params params;                    // the type parameters, for re-creation
  std::optional<std::string> name;
  bool N = false;                   // n == 'N': at least one, maybe more
  int n = 1;
  bool req = true;
  bool positional = true;
  // working state, only meaningful inside validate()
  int numseen = 0;

  bool is_prefix() const { return type->name() == "CephPrefix"; }
  bool is_string() const { return type->name() == "CephString"; }
  bool is_bool() const { return type->name() == "CephBool"; }
  bool is_choices() const { return type->name() == "CephChoices"; }

  std::string str() const;
  std::string helpstr() const;
  std::vector<std::string> complete(const std::string& s) const {
    return type->complete(s);
  }
};

using Signature = std::vector<ArgDesc>;

// A signature is a JSON array of strings (literal words) and objects
Signature parse_funcsig(const json_spirit::Array& sig);
Signature parse_funcsig(std::string_view json_array);

std::string concise_sig(const Signature& sig);

// JSON description of a signature (name, req, N, helpstr, ...), used by
// language bindings.
std::string describe_sig(const Signature& sig);

struct Command {
  std::string tag;                           // "cmd001"
  std::shared_ptr<const Signature> sig;
  uint64_t flags = 0;
  std::string help;
  json_spirit::Object meta;                  // everything but "sig"
};

class CommandTable {
 public:
  // Parse the output of get_command_descriptions.  Commands whose
  // "avail" does not mention consumer (e.g. "cli") are dropped.
  static CommandTable from_json(std::string_view json,
                                std::string_view consumer);

  // A table holding one anonymous command (tag "sig"), used to validate
  // against a hand-written signature.
  static CommandTable from_sig(Signature sig, uint64_t flags = 0);

  const std::vector<Command>& commands() const { return commands_; }
  const Command* find(std::string_view tag) const;
  // completions for word at argument idx of command tag
  std::vector<std::string> complete(std::string_view tag, size_t idx,
                                    const std::string& word) const;
  // JSON object keyed by tag; each value has the original keys plus a
  // "sig" array of argument descriptions (see describe_sig()) and
  // "concise" (concise_sig()).
  std::string describe_json() const;
 private:
  std::vector<Command> commands_;
};

struct ValidatedArgs {
  json_spirit::Object args;     // in insertion order
  std::string json() const;
  bool empty() const { return args.empty(); }
};

// Validate words against a single signature.  Throws Error.  Notes meant
// for stderr are appended to *diag.
ValidatedArgs validate(const Signature& sig,
                       const std::vector<std::string>& words,
                       uint64_t flags = 0,
                       bool partial = false,
                       std::string* diag = nullptr);

struct CommandRef {
  const Signature* sig;
  uint64_t flags;
  const std::string* help;
};

struct ValidateResult {
  bool ok = false;
  ValidatedArgs args;
  std::string diag;              // what the Python code wrote to stderr
};

// Find the command matching words and parse its arguments.
ValidateResult validate_command(std::span<const CommandRef> cmds,
                                const std::vector<std::string>& words,
                                bool verbose = false);
ValidateResult validate_command(const CommandTable& table,
                                const std::vector<std::string>& words,
                                bool verbose = false);

struct Target {
  std::string type;              // "mon", "osd", "mgr", "pg", "mds", ...
  std::optional<std::string> id;
};

// Minimal validation to work out which daemon should receive a command.
// Throws Error for an invalid 'tell' target.
Target find_cmd_target(const std::vector<std::string>& words);

// Split a command line into words; understands '', "" and backslashes.
// Throws Error on an unterminated quote.
std::vector<std::string> tokenize(std::string_view line);

} // namespace ceph::cmd_parser
