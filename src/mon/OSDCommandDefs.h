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

struct Dump {
  static constexpr std::string_view cmdstring =
    "osd dump "
    "name=epoch,type=CephInt,range=0,req=false";
  static constexpr std::string_view prefix = "osd dump";
  static constexpr std::string_view help = "print summary of OSD map";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Dump> {
    std::optional<int64_t> epoch{};
  };
};
BOOST_DESCRIBE_STRUCT(Dump::Request, (), (epoch))

struct Info {
  static constexpr std::string_view cmdstring =
    "osd info "
    "name=id,type=CephOsdName,req=false";
  static constexpr std::string_view prefix = "osd info";
  static constexpr std::string_view help =
    "print osd's {id} information (instead of all osds from map)";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Info> {
    std::optional<int64_t> id{};
  };
};
BOOST_DESCRIBE_STRUCT(Info::Request, (), (id))

struct Tree {
  static constexpr std::string_view cmdstring =
    "osd tree "
    "name=epoch,type=CephInt,range=0,req=false "
    "name=states,type=CephChoices,strings=up|down|in|out|destroyed,n=N,req=false";
  static constexpr std::string_view prefix = "osd tree";
  static constexpr std::string_view help = "print OSD tree";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Tree> {
    std::optional<int64_t> epoch{};
    std::vector<std::string> states;
  };
};
BOOST_DESCRIBE_STRUCT(Tree::Request, (), (epoch, states))

struct TreeFrom {
  static constexpr std::string_view cmdstring =
    "osd tree-from "
    "name=epoch,type=CephInt,range=0,req=false "
    "name=bucket,type=CephString "
    "name=states,type=CephChoices,strings=up|down|in|out|destroyed,n=N,req=false";
  static constexpr std::string_view prefix = "osd tree-from";
  static constexpr std::string_view help = "print OSD tree in bucket";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, TreeFrom> {
    std::optional<int64_t> epoch{};
    std::string bucket;
    std::vector<std::string> states;
  };
};
BOOST_DESCRIBE_STRUCT(TreeFrom::Request, (), (epoch, bucket, states))

struct Ls {
  static constexpr std::string_view cmdstring =
    "osd ls "
    "name=epoch,type=CephInt,range=0,req=false";
  static constexpr std::string_view prefix = "osd ls";
  static constexpr std::string_view help = "show all OSD ids";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Ls> {
    std::optional<int64_t> epoch{};
  };
};
BOOST_DESCRIBE_STRUCT(Ls::Request, (), (epoch))

struct GetMap {
  static constexpr std::string_view cmdstring =
    "osd getmap "
    "name=epoch,type=CephInt,range=0,req=false";
  static constexpr std::string_view prefix = "osd getmap";
  static constexpr std::string_view help = "get OSD map";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, GetMap> {
    std::optional<int64_t> epoch{};
  };
};
BOOST_DESCRIBE_STRUCT(GetMap::Request, (), (epoch))

struct GetCrushMap {
  static constexpr std::string_view cmdstring =
    "osd getcrushmap "
    "name=epoch,type=CephInt,range=0,req=false";
  static constexpr std::string_view prefix = "osd getcrushmap";
  static constexpr std::string_view help = "get CRUSH map";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, GetCrushMap> {
    std::optional<int64_t> epoch{};
  };
};
BOOST_DESCRIBE_STRUCT(GetCrushMap::Request, (), (epoch))

struct LsTree {
  static constexpr std::string_view cmdstring =
    "osd ls-tree "
    "name=epoch,type=CephInt,range=0,req=false "
    "name=name,type=CephString,req=true";
  static constexpr std::string_view prefix = "osd ls-tree";
  static constexpr std::string_view help =
    "show OSD ids under bucket <name> in the CRUSH map";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, LsTree> {
    std::optional<int64_t> epoch{};
    std::string name;
  };
};
BOOST_DESCRIBE_STRUCT(LsTree::Request, (), (epoch, name))

struct Find {
  static constexpr std::string_view cmdstring =
    "osd find "
    "name=id,type=CephOsdName";
  static constexpr std::string_view prefix = "osd find";
  static constexpr std::string_view help =
    "find osd <id> in the CRUSH map and show its location";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Find> {
    int64_t id = 0;
  };
};
BOOST_DESCRIBE_STRUCT(Find::Request, (), (id))

struct Metadata {
  static constexpr std::string_view cmdstring =
    "osd metadata "
    "name=id,type=CephOsdName,req=false";
  static constexpr std::string_view prefix = "osd metadata";
  static constexpr std::string_view help =
    "fetch metadata for osd {id} (default all)";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Metadata> {
    std::optional<int64_t> id{};
  };
};
BOOST_DESCRIBE_STRUCT(Metadata::Request, (), (id))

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
using All = boost::mp11::mp_list<Stat, Dump, Info, Tree, TreeFrom, Ls,
                                        GetMap, GetCrushMap, LsTree, Find, Metadata,
                                        SetFlag>;

} // namespace ceph::mon::cmd::osd
