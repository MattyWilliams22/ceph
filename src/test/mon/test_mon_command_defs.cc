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

/*
 * Every entry of mon/MonCommands.h must be accounted for: it has to be on
 * the allow-list in mon_command_allow_list.h, and the allow-list must not
 * contain anything that is not in the table.
 *
 * This test deliberately does not link the mon library: it only needs the
 * text of the table.
 */

#include <algorithm>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"

#include "mon_command_allow_list.h"

namespace {

// Same idea as Monitor.cc and get_command_descriptions.cc: expand the table
// with our own macros.  Only the signature text is kept.
#undef FLAG
#undef COMMAND
#undef COMMAND_WITH_FLAG
#define FLAG(f) 0
#define COMMAND(parsesig, helptext, modulename, req_perms) parsesig,
#define COMMAND_WITH_FLAG(parsesig, helptext, modulename, req_perms, flags) \
  parsesig,
const std::string_view table_signatures[] = {
#include "mon/MonCommands.h"
};
#undef COMMAND
#undef COMMAND_WITH_FLAG

// The prefix is the run of leading words that have no '=' and are not the
// "--" marker.  "--" is not a word: dump_cmd_to_json() in common/cmdparse.cc
// drops it and only uses it to mark the arguments after it as non-positional.
// Only the leading run counts, so a "--" later in a signature changes nothing.
std::string prefix_of(std::string_view sig)
{
  std::string out;
  size_t pos = 0;
  while (pos < sig.size()) {
    while (pos < sig.size() && sig[pos] == ' ') {
      ++pos;
    }
    size_t end = sig.find(' ', pos);
    if (end == std::string_view::npos) {
      end = sig.size();
    }
    std::string_view word = sig.substr(pos, end - pos);
    if (word.empty() || word == "--" ||
        word.find('=') != std::string_view::npos) {
      break;
    }
    if (!out.empty()) {
      out += ' ';
    }
    out += word;
    pos = end;
  }
  return out;
}

std::map<std::string, int> table_prefix_counts()
{
  std::map<std::string, int> m;
  for (auto sig : table_signatures) {
    ++m[prefix_of(sig)];
  }
  return m;
}

std::map<std::string, int> allow_list_counts()
{
  std::map<std::string, int> m;
  for (const auto& e : mon_command_allow_list) {
    ++m[std::string(e.prefix)];
  }
  return m;
}

} // namespace

TEST(MonCommandDefs, PrefixParsing)
{
  EXPECT_EQ("osd set", prefix_of("osd set name=key,type=CephChoices,n=N"));
  EXPECT_EQ("osd pool set", prefix_of("osd pool set "
                                      "name=pool,type=CephPoolname"));
  EXPECT_EQ("osd pool default set",
            prefix_of("osd pool default set -- name=pool_type,type=CephString"));
  EXPECT_EQ("osd pool create",
            prefix_of("osd pool create name=pool,type=CephPoolname -- "
                      "name=crush_rule,type=CephString"));
  EXPECT_EQ("mon_status", prefix_of("mon_status"));
  EXPECT_EQ("", prefix_of("name=x,type=CephString"));
}

TEST(MonCommandDefs, TableHasNoEmptyPrefix)
{
  for (auto sig : table_signatures) {
    EXPECT_NE("", prefix_of(sig)) << "signature without a prefix: " << sig;
  }
}

// Every table entry is on the allow-list, once per entry.
TEST(MonCommandDefs, EveryCommandIsCovered)
{
  auto table = table_prefix_counts();
  auto allowed = allow_list_counts();
  std::ostringstream missing;
  for (const auto& [prefix, n] : table) {
    auto it = allowed.find(prefix);
    int have = it == allowed.end() ? 0 : it->second;
    if (have < n) {
      missing << "  '" << prefix << "' (" << n << " in MonCommands.h, "
              << have << " on the allow-list)\n";
    }
  }
  EXPECT_TRUE(missing.str().empty())
    << "These commands are in mon/MonCommands.h but not on the allow-list "
       "in mon_command_allow_list.h.\n"
    << missing.str();
}

// The allow-list has no row that the table does not have.  This is what
// makes the list shrink when a command is removed or converted.
TEST(MonCommandDefs, AllowListHasNoStaleRows)
{
  auto table = table_prefix_counts();
  auto allowed = allow_list_counts();
  std::ostringstream stale;
  for (const auto& [prefix, n] : allowed) {
    auto it = table.find(prefix);
    int have = it == table.end() ? 0 : it->second;
    if (n > have) {
      stale << "  '" << prefix << "' (" << n << " on the allow-list, "
            << have << " in MonCommands.h)\n";
    }
  }
  EXPECT_TRUE(stale.str().empty())
    << "These allow-list rows have no matching entry in mon/MonCommands.h. "
       "Delete them from mon_command_allow_list.h.\n"
    << stale.str();
}

TEST(MonCommandDefs, AllowListRowsAreWellFormed)
{
  for (const auto& e : mon_command_allow_list) {
    EXPECT_FALSE(e.prefix.empty());
    EXPECT_FALSE(e.where.empty()) << "row '" << e.prefix << "' has no reason";
    EXPECT_EQ(e.prefix, prefix_of(e.prefix))
      << "row '" << e.prefix << "' is not a bare prefix";
  }
}
