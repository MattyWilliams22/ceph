// -*- mode:C++; tab-width:8; c-basic-offset:2; indent-tabs-mode:nil -*-
// vim: ts=8 sw=2 sts=2 expandtab

#pragma once

// Track B test helper: run a `ceph` CLI command from a C++ integration test.
//
// This starts the real `ceph` binary as a child process (through
// SubProcessTimed), so it reuses everything `ceph.in` does (argument parsing
// and validation, target routing, `tell`, `--format`, error text). It is
// meant for one-off setup and inspection in tests that already run against a
// live cluster (vstart, teuthology). It is not for unit tests of production
// code, and costs about 0.7 s per call.
//
// Tests that need the raw signed return value of the command, or that run
// many commands in a loop, should keep using Rados::mon_command.

#include <chrono>
#include <string>
#include <vector>

namespace ceph::test {

struct CliResult {
  // Exit status of the command. 0 on success. Note that `ceph` negates a
  // negative errno into the exit status, so -ENOENT is reported as 2 and the
  // sign is lost. 128 + signal number when the command was killed by a signal
  // (this includes the SIGKILL sent after a timeout, see timed_out). 1, with
  // a message in `err`, if the program could not be executed. -1 if the
  // child process could not be created at all.
  int exit_code = -1;
  std::string out;  // stdout
  std::string err;  // stderr, followed by what SubProcess reports about the exit
  bool timed_out = false;

  bool ok() const { return exit_code == 0; }
};

struct CliOptions {
  // Pass `-f json`. `ceph` prints plain text without it.
  bool json = false;
  // The process is killed after this long. Also passed as --connect-timeout.
  // Zero means no timeout.
  std::chrono::seconds timeout{60};
};

// Run `ceph <args...>`. Each element of `args` is one argv entry, so values
// containing spaces or quotes are passed through unchanged:
//   cli({"osd", "pool", "get", pool, "size"})
//
// The cluster identity follows the same rules as connect_cluster_pp():
// CEPH_CONF and CEPH_ARGS are inherited from the environment, and --id is
// taken from CEPH_CLIENT_ID. The command's stdin is at EOF.
CliResult cli(const std::vector<std::string>& args,
              const CliOptions& opts = {});

// Same, with `-f json`.
CliResult cli_json(const std::vector<std::string>& args,
                   CliOptions opts = {});

// Convenience form taking one string. `cmdline` is split on white space,
// with 'single' and "double" quotes grouping words (and \ escaping inside
// double quotes). It has its own name because a two-element braced list such
// as cli({"osd", "stat"}) would be ambiguous with a std::string overload.
CliResult cli_line(const std::string& cmdline, const CliOptions& opts = {});

// The splitter used by cli_line().
std::vector<std::string> split_command_line(const std::string& cmdline);

// The pieces cli() is built from, exposed so they can be tested without a
// cluster or a real `ceph` binary.

// $CEPH_BIN/ceph if that file exists (add_ceph_test sets CEPH_BIN), otherwise
// plain "ceph", which is looked up in $PATH.
std::string find_ceph_binary();

// The arguments cli() passes to `ceph`: --connect-timeout, --id, -f json and
// then `args`.
std::vector<std::string> make_ceph_args(const std::vector<std::string>& args,
                                        const CliOptions& opts);

// Run `program args...`, collecting stdout and stderr. stdin is at EOF.
// The program is killed (SIGKILL to its whole process group) after `timeout`
// unless that is zero.
CliResult run_command(const std::string& program,
                      const std::vector<std::string>& args,
                      std::chrono::seconds timeout);

} // namespace ceph::test
