// -*- mode:C++; tab-width:8; c-basic-offset:2; indent-tabs-mode:nil -*-
// vim: ts=8 sw=2 sts=2 expandtab

// Unit tests for cli_helper. They need neither a cluster nor a real `ceph`
// binary: cli() is pointed at a fake `ceph` shell script through CEPH_BIN.

#include "test/librados/cli_helper.h"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"

using namespace std::chrono_literals;
using namespace ceph::test;

namespace {

namespace fs = std::filesystem;

// Sets (or unsets, with std::nullopt) an environment variable and restores
// the previous state on destruction.
class ScopedEnv {
public:
  ScopedEnv(const char* name, std::optional<std::string> value)
    : name(name)
  {
    if (const char* old = getenv(name)) {
      saved = old;
    }
    set(value);
  }
  ~ScopedEnv() { set(saved); }

private:
  void set(const std::optional<std::string>& value)
  {
    if (value) {
      setenv(name, value->c_str(), 1);
    } else {
      unsetenv(name);
    }
  }

  const char* name;
  std::optional<std::string> saved;
};

// A temporary directory that is removed again at the end of the test.
class CliHelperTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    std::string tmpl = (fs::temp_directory_path() / "cli_helper_XXXXXX").string();
    ASSERT_NE(nullptr, mkdtemp(tmpl.data()));
    dir = tmpl;
  }

  void TearDown() override
  {
    std::error_code ec;
    fs::remove_all(dir, ec);
  }

  // Installs an executable shell script `ceph` in the temp directory.
  void write_fake_ceph(const std::string& body)
  {
    auto path = dir / "ceph";
    {
      std::ofstream f(path);
      f << "#!/bin/sh\n" << body << "\n";
    }
    fs::permissions(path,
                    fs::perms::owner_all | fs::perms::group_read |
                    fs::perms::group_exec | fs::perms::others_read |
                    fs::perms::others_exec);
  }

  fs::path dir;
};

// Prints each argument on its own line, as "[arg]".
const char* const echo_args_script = R"(for a in "$@"; do echo "[$a]"; done)";

} // anonymous namespace

// ---- split_command_line ----------------------------------------------------

TEST(SplitCommandLine, Empty)
{
  EXPECT_TRUE(split_command_line("").empty());
  EXPECT_TRUE(split_command_line("   \t\n ").empty());
}

TEST(SplitCommandLine, Words)
{
  EXPECT_EQ((std::vector<std::string>{"osd", "set", "noautoscale"}),
            split_command_line("osd set noautoscale"));
  EXPECT_EQ((std::vector<std::string>{"a", "b", "c"}),
            split_command_line("  a \t b\n c  "));
}

TEST(SplitCommandLine, SingleQuotes)
{
  EXPECT_EQ((std::vector<std::string>{"config", "set", "a b", "c"}),
            split_command_line("config set 'a b' c"));
  // Nothing is special inside single quotes.
  EXPECT_EQ((std::vector<std::string>{R"(a\b "c")"}),
            split_command_line(R"('a\b "c"')"));
}

TEST(SplitCommandLine, DoubleQuotes)
{
  EXPECT_EQ((std::vector<std::string>{"a b", "c"}),
            split_command_line(R"("a b" c)"));
  EXPECT_EQ((std::vector<std::string>{R"(say "hi")"}),
            split_command_line(R"("say \"hi\"")"));
  EXPECT_EQ((std::vector<std::string>{"it's"}),
            split_command_line(R"("it's")"));
}

TEST(SplitCommandLine, EmptyQuotedWordIsKept)
{
  EXPECT_EQ((std::vector<std::string>{"a", "", "b"}),
            split_command_line("a '' b"));
  EXPECT_EQ((std::vector<std::string>{""}), split_command_line(R"("")"));
}

TEST(SplitCommandLine, QuotesJoinAdjacentText)
{
  EXPECT_EQ((std::vector<std::string>{"key=a b"}),
            split_command_line(R"(key="a b")"));
  EXPECT_EQ((std::vector<std::string>{"ab"}), split_command_line("'a'\"b\""));
}

TEST(SplitCommandLine, UnterminatedQuoteTakesTheRest)
{
  EXPECT_EQ((std::vector<std::string>{"a", "b c"}),
            split_command_line("a 'b c"));
}

TEST(SplitCommandLine, TrailingBackslashInDoubleQuotes)
{
  EXPECT_EQ((std::vector<std::string>{"a\\"}), split_command_line(R"("a\)"));
}

// ---- find_ceph_binary ------------------------------------------------------

TEST_F(CliHelperTest, FindCephBinaryWithoutCephBin)
{
  ScopedEnv env("CEPH_BIN", std::nullopt);
  EXPECT_EQ("ceph", find_ceph_binary());
}

TEST_F(CliHelperTest, FindCephBinaryEmptyCephBin)
{
  ScopedEnv env("CEPH_BIN", "");
  EXPECT_EQ("ceph", find_ceph_binary());
}

TEST_F(CliHelperTest, FindCephBinaryUsesCephBin)
{
  write_fake_ceph("true");
  ScopedEnv env("CEPH_BIN", dir.string());
  EXPECT_EQ((dir / "ceph").string(), find_ceph_binary());
}

TEST_F(CliHelperTest, FindCephBinaryFallsBackWhenMissing)
{
  // The directory exists but holds no `ceph`.
  ScopedEnv env("CEPH_BIN", dir.string());
  EXPECT_EQ("ceph", find_ceph_binary());
}

TEST_F(CliHelperTest, FindCephBinaryIgnoresDirectoryNamedCeph)
{
  fs::create_directory(dir / "ceph");
  ScopedEnv env("CEPH_BIN", dir.string());
  EXPECT_EQ("ceph", find_ceph_binary());
}

// ---- make_ceph_args --------------------------------------------------------

TEST(MakeCephArgs, Defaults)
{
  ScopedEnv env("CEPH_CLIENT_ID", std::nullopt);
  EXPECT_EQ((std::vector<std::string>{"--connect-timeout", "60",
                                      "osd", "stat"}),
            make_ceph_args({"osd", "stat"}, {}));
}

TEST(MakeCephArgs, ClientId)
{
  ScopedEnv env("CEPH_CLIENT_ID", "admin");
  EXPECT_EQ((std::vector<std::string>{"--connect-timeout", "60",
                                      "--id", "admin", "osd", "stat"}),
            make_ceph_args({"osd", "stat"}, {}));
}

TEST(MakeCephArgs, EmptyClientIdIsIgnored)
{
  ScopedEnv env("CEPH_CLIENT_ID", "");
  EXPECT_EQ((std::vector<std::string>{"--connect-timeout", "60", "osd"}),
            make_ceph_args({"osd"}, {}));
}

TEST(MakeCephArgs, Json)
{
  ScopedEnv env("CEPH_CLIENT_ID", std::nullopt);
  CliOptions opts;
  opts.json = true;
  EXPECT_EQ((std::vector<std::string>{"--connect-timeout", "60", "-f", "json",
                                      "osd", "dump"}),
            make_ceph_args({"osd", "dump"}, opts));
}

TEST(MakeCephArgs, TimeoutValue)
{
  ScopedEnv env("CEPH_CLIENT_ID", std::nullopt);
  CliOptions opts;
  opts.timeout = 7s;
  EXPECT_EQ((std::vector<std::string>{"--connect-timeout", "7", "status"}),
            make_ceph_args({"status"}, opts));
}

TEST(MakeCephArgs, ZeroTimeoutOmitsConnectTimeout)
{
  ScopedEnv env("CEPH_CLIENT_ID", std::nullopt);
  CliOptions opts;
  opts.timeout = 0s;
  EXPECT_EQ((std::vector<std::string>{"status"}),
            make_ceph_args({"status"}, opts));
}

TEST(MakeCephArgs, ArgumentsArePassedThroughUnchanged)
{
  ScopedEnv env("CEPH_CLIENT_ID", std::nullopt);
  auto full = make_ceph_args({"config", "set", "a b", "it's \"x\"", ""}, {});
  ASSERT_EQ(7u, full.size());
  EXPECT_EQ("a b", full[4]);
  EXPECT_EQ("it's \"x\"", full[5]);
  EXPECT_EQ("", full[6]);
}

// ---- run_command -----------------------------------------------------------

TEST(RunCommand, CapturesStdout)
{
  auto r = run_command("/bin/sh", {"-c", "echo hello"}, 30s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_TRUE(r.ok());
  EXPECT_EQ("hello\n", r.out);
  EXPECT_EQ("", r.err);
  EXPECT_FALSE(r.timed_out);
}

TEST(RunCommand, CapturesStderrSeparately)
{
  auto r = run_command("/bin/sh", {"-c", "echo out; echo err >&2"}, 30s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_EQ("out\n", r.out);
  EXPECT_EQ("err\n", r.err);
}

TEST(RunCommand, ExitCode)
{
  auto r = run_command("/bin/sh", {"-c", "echo oops >&2; exit 13"}, 30s);
  EXPECT_EQ(13, r.exit_code);
  EXPECT_FALSE(r.ok());
  EXPECT_FALSE(r.timed_out);
  // The command's own stderr comes first, then what SubProcess reports.
  EXPECT_EQ(0u, r.err.find("oops\n"));
  EXPECT_NE(std::string::npos, r.err.find("exit status: 13"));
}

TEST(RunCommand, ExitCodeWithoutTimeout)
{
  auto r = run_command("/bin/sh", {"-c", "echo x; exit 4"}, 0s);
  EXPECT_EQ(4, r.exit_code);
  EXPECT_EQ("x\n", r.out);
  EXPECT_FALSE(r.timed_out);
}

TEST(RunCommand, ArgumentsAreNotSplitOrExpanded)
{
  auto r = run_command("/bin/sh",
                       {"-c", R"(for a in "$@"; do echo "[$a]"; done)", "sh",
                        "a b", "it's \"x\"", "$HOME", "*", ""},
                       30s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_EQ("[a b]\n[it's \"x\"]\n[$HOME]\n[*]\n[]\n", r.out);
}

TEST(RunCommand, StdinIsAtEof)
{
  // `cat` only returns if stdin reaches EOF.
  auto r = run_command("cat", {}, 30s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_EQ("", r.out);
  EXPECT_FALSE(r.timed_out);
}

TEST(RunCommand, StdinIsNotClosedDescriptor)
{
  // Descriptor 0 must be open (python starts with sys.stdin = None when it is
  // not). A closed descriptor makes `read` print an error on stderr, while an
  // open one at EOF fails silently.
  auto r = run_command("/bin/sh", {"-c", "read -r line; echo \"eof:$?\""}, 30s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_EQ("eof:1\n", r.out);
  EXPECT_EQ("", r.err);
}

TEST(RunCommand, LargeOutputOnBothStreamsDoesNotDeadlock)
{
  // Well over the pipe capacity on both pipes at once.
  auto r = run_command(
      "/bin/sh",
      {"-c", "head -c 1000000 /dev/zero | tr '\\0' o; "
             "head -c 1000000 /dev/zero | tr '\\0' e >&2"},
      60s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_EQ(1000000u, r.out.size());
  EXPECT_EQ(1000000u, r.err.size());
  EXPECT_TRUE(r.out == std::string(1000000, 'o'));
  EXPECT_TRUE(r.err == std::string(1000000, 'e'));
}

TEST(RunCommand, ProgramNotFound)
{
  auto r = run_command("/nonexistent/cli_helper_test_program", {}, 30s);
  EXPECT_FALSE(r.ok());
  EXPECT_EQ(1, r.exit_code);
  EXPECT_NE(std::string::npos, r.err.find("exec failed"));
  EXPECT_FALSE(r.timed_out);
}

TEST(RunCommand, ProgramNotFoundWithoutTimeout)
{
  auto r = run_command("/nonexistent/cli_helper_test_program", {}, 0s);
  EXPECT_EQ(1, r.exit_code);
  EXPECT_NE(std::string::npos, r.err.find("exec failed"));
}

TEST(RunCommand, Timeout)
{
  const auto start = std::chrono::steady_clock::now();
  auto r = run_command("/bin/sh", {"-c", "echo started; sleep 60; echo done"},
                       1s);
  const auto elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_TRUE(r.timed_out);
  EXPECT_FALSE(r.ok());
  EXPECT_EQ(128 + SIGKILL, r.exit_code);
  // Output produced before the kill is kept, and what comes after is not.
  EXPECT_EQ("started\n", r.out);
  EXPECT_GE(elapsed, 1s);
  EXPECT_LT(elapsed, 30s);
}

TEST(RunCommand, TimeoutKillsTheWholeProcessGroup)
{
  // The shell forks a background sleep that keeps stdout open. If only the
  // shell were killed, reading stdout would block until that sleep ends.
  const auto start = std::chrono::steady_clock::now();
  auto r = run_command("/bin/sh", {"-c", "sleep 60 & wait"}, 1s);
  const auto elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_TRUE(r.timed_out);
  EXPECT_LT(elapsed, 30s);
}

TEST(RunCommand, FastCommandIsNotTimedOut)
{
  auto r = run_command("true", {}, 30s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_FALSE(r.timed_out);
}

TEST(RunCommand, KilledBySignalIsNotATimeout)
{
  auto r = run_command("/bin/sh", {"-c", "kill -TERM $$"}, 30s);
  EXPECT_EQ(128 + SIGTERM, r.exit_code);
  EXPECT_FALSE(r.timed_out);
}

TEST(RunCommand, ZeroTimeoutMeansNoTimeout)
{
  auto r = run_command("/bin/sh", {"-c", "sleep 2; echo done"}, 0s);
  EXPECT_EQ(0, r.exit_code);
  EXPECT_EQ("done\n", r.out);
  EXPECT_FALSE(r.timed_out);
}

TEST(RunCommand, CanBeCalledRepeatedly)
{
  for (int i = 0; i < 20; ++i) {
    auto r = run_command("/bin/sh", {"-c", "echo " + std::to_string(i)}, 30s);
    ASSERT_EQ(0, r.exit_code);
    ASSERT_EQ(std::to_string(i) + "\n", r.out);
  }
}

// ---- cli, cli_json, cli_line -----------------------------------------------

TEST_F(CliHelperTest, CliPassesArguments)
{
  write_fake_ceph(echo_args_script);
  ScopedEnv bin("CEPH_BIN", dir.string());
  ScopedEnv id("CEPH_CLIENT_ID", std::nullopt);

  auto r = cli({"osd", "pool", "get", "my pool", "size"});
  EXPECT_EQ(0, r.exit_code);
  EXPECT_TRUE(r.ok());
  EXPECT_EQ("[--connect-timeout]\n[60]\n[osd]\n[pool]\n[get]\n[my pool]\n"
            "[size]\n",
            r.out);
  EXPECT_FALSE(r.timed_out);
}

TEST_F(CliHelperTest, CliPassesClientId)
{
  write_fake_ceph(echo_args_script);
  ScopedEnv bin("CEPH_BIN", dir.string());
  ScopedEnv id("CEPH_CLIENT_ID", "client.test");

  auto r = cli({"status"});
  EXPECT_EQ("[--connect-timeout]\n[60]\n[--id]\n[client.test]\n[status]\n",
            r.out);
}

TEST_F(CliHelperTest, CliJson)
{
  write_fake_ceph(echo_args_script);
  ScopedEnv bin("CEPH_BIN", dir.string());
  ScopedEnv id("CEPH_CLIENT_ID", std::nullopt);

  auto r = cli_json({"osd", "dump"});
  EXPECT_EQ("[--connect-timeout]\n[60]\n[-f]\n[json]\n[osd]\n[dump]\n", r.out);
}

TEST_F(CliHelperTest, CliJsonKeepsOtherOptions)
{
  write_fake_ceph(echo_args_script);
  ScopedEnv bin("CEPH_BIN", dir.string());
  ScopedEnv id("CEPH_CLIENT_ID", std::nullopt);

  CliOptions opts;
  opts.timeout = 5s;
  auto r = cli_json({"status"}, opts);
  EXPECT_EQ("[--connect-timeout]\n[5]\n[-f]\n[json]\n[status]\n", r.out);
}

TEST_F(CliHelperTest, CliLineSplitsTheCommand)
{
  write_fake_ceph(echo_args_script);
  ScopedEnv bin("CEPH_BIN", dir.string());
  ScopedEnv id("CEPH_CLIENT_ID", std::nullopt);

  auto r = cli_line("config set global key 'a value'");
  EXPECT_EQ("[--connect-timeout]\n[60]\n[config]\n[set]\n[global]\n[key]\n"
            "[a value]\n",
            r.out);
}

TEST_F(CliHelperTest, CliReturnsExitCodeAndStderr)
{
  write_fake_ceph("echo 'Error EINVAL: bad command' >&2; exit 22");
  ScopedEnv bin("CEPH_BIN", dir.string());

  auto r = cli({"nonsense"});
  EXPECT_EQ(22, r.exit_code);
  EXPECT_FALSE(r.ok());
  EXPECT_EQ("", r.out);
  EXPECT_EQ(0u, r.err.find("Error EINVAL: bad command\n"));
}

TEST_F(CliHelperTest, CliTimeout)
{
  write_fake_ceph("sleep 60");
  ScopedEnv bin("CEPH_BIN", dir.string());

  CliOptions opts;
  opts.timeout = 1s;
  const auto start = std::chrono::steady_clock::now();
  auto r = cli({"status"}, opts);
  const auto elapsed = std::chrono::steady_clock::now() - start;

  EXPECT_TRUE(r.timed_out);
  EXPECT_FALSE(r.ok());
  EXPECT_LT(elapsed, 30s);
}

TEST_F(CliHelperTest, CliStdinIsAtEof)
{
  // Like the real `ceph`, the fake one would block on stdin if it were left
  // open.
  write_fake_ceph("cat; echo finished");
  ScopedEnv bin("CEPH_BIN", dir.string());

  auto r = cli({"status"});
  EXPECT_EQ(0, r.exit_code);
  EXPECT_EQ("finished\n", r.out);
}

TEST_F(CliHelperTest, CliWithMissingBinary)
{
  // No CEPH_BIN, and a PATH without `ceph`.
  ScopedEnv bin("CEPH_BIN", std::nullopt);
  ScopedEnv path("PATH", dir.string());

  auto r = cli({"status"});
  EXPECT_FALSE(r.ok());
  EXPECT_NE(std::string::npos, r.err.find("exec failed"));
}
