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
 * Typed definitions of the OSDMonitor commands.
 *
 * One struct per command.  mon/MonCommands.h refers to it with
 * COMMAND_DEF(...), so the signature, help text, module, permissions and
 * flags exist once.  The nested Request builds the JSON that the `ceph`
 * CLI would send (see MonCommandDef.h).
 *
 * To add a command:
 *   1. copy cmdstring and help from MonCommands.h into a new struct below;
 *   2. add a Request member for each argument, and list the members in
 *      BOOST_DESCRIBE_STRUCT, in signature order;
 *   3. replace the text in MonCommands.h with COMMAND_DEF(<the struct>);
 *   4. add the struct to `All` at the end of this file.
 * unittest_mon_command_defs fails if any of these is missed or does not
 * agree with the others.
 *
 * Keep each string constant to plain string literals (and the macros of
 * MonCommandChars.h): doc/_ext/ceph_commands.py reads them with a C
 * preprocessor written in Python.
 *
 * This header must not include any monitor header, so tests and tools can
 * use it without linking the mon library.
 */

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <boost/mp11/list.hpp>

#include "mon/MonCommandChars.h"
#include "mon/MonCommandDef.h"

namespace ceph::mon::cmd::osd {

struct Stat {
  static constexpr std::string_view cmdstring = "osd stat";
  static constexpr std::string_view prefix = "osd stat";
  static constexpr std::string_view help = "print summary of OSD map";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Stat> {};
};
BOOST_DESCRIBE_STRUCT(Stat::Request, (), ())

struct SetFlag {
  static constexpr std::string_view cmdstring =
    "osd set "
    "name=key,type=CephChoices,strings=full|pause|noup|nodown|"
    "noout|noin|nobackfill|norebalance|norecover|noscrub|nodeep-scrub|"
    "notieragent|nosnaptrim|pglog_hardlimit|noautoscale,n=N "
    "name=yes_i_really_mean_it,type=CephBool,req=false";
  static constexpr std::string_view prefix = "osd set";
  static constexpr std::string_view help = "set <key> [<key>...]";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "rw";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, SetFlag> {
    std::vector<std::string> key;
    std::optional<bool> yes_i_really_mean_it{};
  };
};
BOOST_DESCRIBE_STRUCT(SetFlag::Request, (), (key, yes_i_really_mean_it))

/// Every definition in this header, in MonCommands.h order.
using All = boost::mp11::mp_list<Stat, SetFlag>;

} // namespace ceph::mon::cmd::osd
