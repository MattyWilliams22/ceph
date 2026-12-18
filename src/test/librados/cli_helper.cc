// -*- mode:C++; tab-width:8; c-basic-offset:2; indent-tabs-mode:nil -*-
// vim: ts=8 sw=2 sts=2 expandtab

#include "test/librados/cli_helper.h"

#include <cctype>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <system_error>
#include <thread>

#include "common/SubProcess.h"
#include "common/safe_io.h"

namespace ceph::test {

namespace {

// Read `fd` until EOF or an error, appending to `out`.
void read_all(int fd, std::string& out)
{
  char buf[8192];
  for (;;) {
    ssize_t n = safe_read(fd, buf, sizeof(buf));
    if (n <= 0) {
      return;
    }
    out.append(buf, n);
  }
}

} // anonymous namespace

std::string find_ceph_binary()
{
  if (const char* dir = getenv("CEPH_BIN"); dir && *dir) {
    auto path = std::filesystem::path(dir) / "ceph";
    std::error_code ec;
    if (std::filesystem::is_regular_file(path, ec)) {
      return path.string();
    }
  }
  return "ceph";
}

std::vector<std::string> make_ceph_args(const std::vector<std::string>& args,
                                        const CliOptions& opts)
{
  std::vector<std::string> full;
  if (opts.timeout.count() > 0) {
    full.push_back("--connect-timeout");
    full.push_back(std::to_string(opts.timeout.count()));
  }
  if (const char* id = getenv("CEPH_CLIENT_ID"); id && *id) {
    full.push_back("--id");
    full.push_back(id);
  }
  if (opts.json) {
    full.push_back("-f");
    full.push_back("json");
  }
  full.insert(full.end(), args.begin(), args.end());
  return full;
}

std::vector<std::string> split_command_line(const std::string& cmdline)
{
  std::vector<std::string> words;
  std::string cur;
  bool in_word = false;
  char quote = 0;

  for (size_t i = 0; i < cmdline.size(); ++i) {
    char c = cmdline[i];
    if (quote) {
      if (c == quote) {
        quote = 0;
      } else if (quote == '"' && c == '\\' && i + 1 < cmdline.size()) {
        cur += cmdline[++i];
      } else {
        cur += c;
      }
    } else if (c == '\'' || c == '"') {
      quote = c;
      in_word = true;
    } else if (isspace(static_cast<unsigned char>(c))) {
      if (in_word) {
        words.push_back(std::move(cur));
        cur.clear();
        in_word = false;
      }
    } else {
      cur += c;
      in_word = true;
    }
  }
  if (in_word) {
    words.push_back(std::move(cur));
  }
  return words;
}

CliResult run_command(const std::string& program,
                      const std::vector<std::string>& args,
                      std::chrono::seconds timeout)
{
  CliResult result;

  // stdin is a pipe that is closed right after the spawn, instead of
  // SubProcess::CLOSE. With CLOSE descriptor 0 is closed in the child, and
  // python then starts with sys.stdin = None, which breaks the
  // sys.stdin.isatty() call in ceph.in. With the pipe the child reads EOF.
  SubProcessTimed child(program.c_str(),
                        SubProcess::PIPE, SubProcess::PIPE, SubProcess::PIPE,
                        static_cast<int>(timeout.count()), SIGKILL);
  for (const auto& a : args) {
    child.add_cmd_arg(a.c_str());
  }

  const auto start = std::chrono::steady_clock::now();
  if (child.spawn() != 0) {
    result.err = "cannot start " + program + ": " + child.err();
    return result;
  }
  child.close_stdin();

  // Read stderr from another thread, so that neither pipe can fill up and
  // block the child while we wait on the other one.
  std::string err;
  std::thread err_reader([&] { read_all(child.get_stderr(), err); });
  read_all(child.get_stdout(), result.out);
  err_reader.join();

  result.exit_code = child.join();
  result.err = std::move(err);
  if (!child.err().empty()) {
    if (!result.err.empty() && result.err.back() != '\n') {
      result.err += '\n';
    }
    result.err += child.err();
  }
  result.timed_out = timeout.count() > 0 &&
    result.exit_code == 128 + SIGKILL &&
    std::chrono::steady_clock::now() - start >= timeout;
  return result;
}

CliResult cli(const std::vector<std::string>& args, const CliOptions& opts)
{
  return run_command(find_ceph_binary(), make_ceph_args(args, opts),
                     opts.timeout);
}

CliResult cli_json(const std::vector<std::string>& args, CliOptions opts)
{
  opts.json = true;
  return cli(args, opts);
}

CliResult cli_line(const std::string& cmdline, const CliOptions& opts)
{
  return cli(split_command_line(cmdline), opts);
}

} // namespace ceph::test
