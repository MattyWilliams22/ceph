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
 * Every entry of mon/MonCommands.h must be accounted for.  An entry is
 * either a typed definition (COMMAND_DEF, listed
 * in ceph::mon::cmd::osd::All) or a row of the allow-list in
 * mon_command_allow_list.h, never both.  The allow-list must not contain
 * anything that is not an undefined entry of the table.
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

#include <boost/mp11/algorithm.hpp>

#include "gtest/gtest.h"

#include "mon/OSDCommandDefs.h"
#include "mon_command_allow_list.h"

namespace {

// Same idea as Monitor.cc and get_command_descriptions.cc: expand the table
// with our own macros.  Only the signature text, and whether it comes from a
// definition, are kept.
struct TableEntry {
  std::string_view sig;
  bool defined;
};
#undef FLAG
#undef COMMAND
#undef COMMAND_WITH_FLAG
#undef COMMAND_DEF
#define FLAG(f) 0
#define COMMAND(parsesig, helptext, modulename, req_perms) {parsesig, false},
#define COMMAND_WITH_FLAG(parsesig, helptext, modulename, req_perms, flags) \
  {parsesig, false},
#define COMMAND_DEF(def) {def::cmdstring, true},
const TableEntry table_entries[] = {
#include "mon/MonCommands.h"
};
#undef COMMAND
#undef COMMAND_WITH_FLAG
#undef COMMAND_DEF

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

// Entries that have no definition: the ones that need an allow-list row.
std::map<std::string, int> table_prefix_counts()
{
  std::map<std::string, int> m;
  for (const auto& e : table_entries) {
    if (!e.defined) {
      ++m[prefix_of(e.sig)];
    }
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
  for (const auto& e : table_entries) {
    EXPECT_NE("", prefix_of(e.sig)) << "signature without a prefix: " << e.sig;
  }
}

// Both directions of "defined and listed": a COMMAND_DEF line names a
// definition that is in `All`, and every definition in `All` has its
// COMMAND_DEF line, at the same position.
TEST(MonCommandDefs, DefinitionsAndTableAgree)
{
  std::vector<std::string> in_table;
  for (const auto& e : table_entries) {
    if (e.defined) {
      in_table.push_back(prefix_of(e.sig));
    }
  }
  std::vector<std::string> in_all;
  boost::mp11::mp_for_each<ceph::mon::cmd::osd::All>([&](auto def) {
    in_all.emplace_back(decltype(def)::prefix);
  });
  EXPECT_EQ(in_all, in_table)
    << "COMMAND_DEF lines in MonCommands.h and the `All` list in "
       "OSDCommandDefs.h must name the same commands in the same order";
}

// What COMMAND_DEF puts in the table is the definition's own text.
TEST(MonCommandDefs, DefinitionPrefixIsThePrefixOfItsCmdstring)
{
  boost::mp11::mp_for_each<ceph::mon::cmd::osd::All>([&](auto def) {
    using D = decltype(def);
    EXPECT_EQ(std::string(D::prefix), prefix_of(D::cmdstring));
  });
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
    << "These commands are in mon/MonCommands.h but have neither a typed "
       "definition nor an allow-list row.\n"
       "Give the new command a definition (see the comment at the top of "
       "mon/OSDCommandDefs.h). Do not add a row to "
       "mon_command_allow_list.h.\n"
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
    << "These allow-list rows have no matching entry in mon/MonCommands.h, "
       "or the command already has a definition. "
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
