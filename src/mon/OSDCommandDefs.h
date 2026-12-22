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
 * This header must not include any monitor header except MonCommand.h (which
 * has no code outside its inline functions), so tests and tools can use it
 * without linking the mon library.
 * A command with flags writes them as `MonCommand::FLAG_X`.
 */

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <boost/mp11/list.hpp>

#include "mon/MonCommand.h"
#include "mon/MonCommandChars.h"
#include "mon/MonCommandDef.h"

namespace ceph::mon::cmd::osd {

struct PgMap {
  static constexpr std::string_view cmdstring =
    "pg map name=pgid,type=CephPgid";
  static constexpr std::string_view prefix = "pg map";
  static constexpr std::string_view help = "show mapping of pg to osds";
  static constexpr std::string_view module = "pg";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, PgMap> {
    std::string pgid;
  };
};
BOOST_DESCRIBE_STRUCT(PgMap::Request, (), (pgid))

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

struct GetMaxOsd {
  static constexpr std::string_view cmdstring = "osd getmaxosd";
  static constexpr std::string_view prefix = "osd getmaxosd";
  static constexpr std::string_view help = "show largest OSD id";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, GetMaxOsd> {};
};
BOOST_DESCRIBE_STRUCT(GetMaxOsd::Request, (), ())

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

struct CountMetadata {
  static constexpr std::string_view cmdstring =
    "osd count-metadata name=property,type=CephString";
  static constexpr std::string_view prefix = "osd count-metadata";
  static constexpr std::string_view help =
    "count OSDs by metadata field property";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CountMetadata> {
    std::string property;
  };
};
BOOST_DESCRIBE_STRUCT(CountMetadata::Request, (), (property))

struct Versions {
  static constexpr std::string_view cmdstring = "osd versions";
  static constexpr std::string_view prefix = "osd versions";
  static constexpr std::string_view help = "check running versions of OSDs";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Versions> {};
};
BOOST_DESCRIBE_STRUCT(Versions::Request, (), ())

struct NumaStatus {
  static constexpr std::string_view cmdstring = "osd numa-status";
  static constexpr std::string_view prefix = "osd numa-status";
  static constexpr std::string_view help = "show NUMA status of OSDs";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, NumaStatus> {};
};
BOOST_DESCRIBE_STRUCT(NumaStatus::Request, (), ())

struct Map {
  static constexpr std::string_view cmdstring =
    "osd map "
    "name=pool,type=CephPoolname "
    "name=object,type=CephObjectname "
    "name=nspace,type=CephString,req=false";
  static constexpr std::string_view prefix = "osd map";
  static constexpr std::string_view help =
    "find pg for <object> in <pool> with [namespace]";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Map> {
    std::string pool;
    std::string object;
    std::optional<std::string> nspace{};
  };
};
BOOST_DESCRIBE_STRUCT(Map::Request, (), (pool, object, nspace))

struct LsPools {
  static constexpr std::string_view cmdstring = "osd lspools";
  static constexpr std::string_view prefix = "osd lspools";
  static constexpr std::string_view help = "list pools";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = MonCommand::FLAG_DEPRECATED;

  struct Request : RequestBase<Request, LsPools> {};
};
BOOST_DESCRIBE_STRUCT(LsPools::Request, (), ())

struct CrushRuleList {
  static constexpr std::string_view cmdstring =
    "osd crush rule list";
  static constexpr std::string_view prefix = "osd crush rule list";
  static constexpr std::string_view help = "list crush rules";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = MonCommand::FLAG_DEPRECATED;

  struct Request : RequestBase<Request, CrushRuleList> {};
};
BOOST_DESCRIBE_STRUCT(CrushRuleList::Request, (), ())

struct CrushRuleLs {
  static constexpr std::string_view cmdstring =
    "osd crush rule ls";
  static constexpr std::string_view prefix = "osd crush rule ls";
  static constexpr std::string_view help = "list crush rules";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushRuleLs> {};
};
BOOST_DESCRIBE_STRUCT(CrushRuleLs::Request, (), ())

struct CrushRuleLsByClass {
  static constexpr std::string_view cmdstring =
    "osd crush rule ls-by-class "
    "name=class,type=CephString,goodchars=" CLASS_GOODCHARS;
  static constexpr std::string_view prefix = "osd crush rule ls-by-class";
  static constexpr std::string_view help =
    "list all crush rules that reference the same <class>";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushRuleLsByClass> {
    std::string class_;
  };
};
BOOST_DESCRIBE_STRUCT(CrushRuleLsByClass::Request, (), (class_))

struct CrushRuleDump {
  static constexpr std::string_view cmdstring =
    "osd crush rule dump "
    "name=name,type=CephString,goodchars=[A-Za-z0-9-_.],req=false";
  static constexpr std::string_view prefix = "osd crush rule dump";
  static constexpr std::string_view help =
    "dump crush rule <name> (default all)";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushRuleDump> {
    std::optional<std::string> name{};
  };
};
BOOST_DESCRIBE_STRUCT(CrushRuleDump::Request, (), (name))

struct CrushDump {
  static constexpr std::string_view cmdstring =
    "osd crush dump";
  static constexpr std::string_view prefix = "osd crush dump";
  static constexpr std::string_view help = "dump crush map";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushDump> {};
};
BOOST_DESCRIBE_STRUCT(CrushDump::Request, (), ())

struct CrushGetTunable {
  static constexpr std::string_view cmdstring =
    "osd crush get-tunable "
    "name=tunable,type=CephChoices,strings=straw_calc_version";
  static constexpr std::string_view prefix = "osd crush get-tunable";
  static constexpr std::string_view help = "get crush tunable <tunable>";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushGetTunable> {
    std::string tunable;
  };
};
BOOST_DESCRIBE_STRUCT(CrushGetTunable::Request, (), (tunable))

struct CrushShowTunables {
  static constexpr std::string_view cmdstring =
    "osd crush show-tunables";
  static constexpr std::string_view prefix = "osd crush show-tunables";
  static constexpr std::string_view help = "show current crush tunables";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushShowTunables> {};
};
BOOST_DESCRIBE_STRUCT(CrushShowTunables::Request, (), ())

struct CrushTree {
  static constexpr std::string_view cmdstring =
    "osd crush tree "
    "name=show_shadow,type=CephBool,req=false";
  static constexpr std::string_view prefix = "osd crush tree";
  static constexpr std::string_view help =
    "dump crush buckets and items in a tree view";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushTree> {
    std::optional<bool> show_shadow{};
  };
};
BOOST_DESCRIBE_STRUCT(CrushTree::Request, (), (show_shadow))

struct CrushLs {
  static constexpr std::string_view cmdstring =
    "osd crush ls "
    "name=node,type=CephString,goodchars=[A-Za-z0-9-_.]";
  static constexpr std::string_view prefix = "osd crush ls";
  static constexpr std::string_view help =
    "list items beneath a node in the CRUSH tree";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushLs> {
    std::string node;
  };
};
BOOST_DESCRIBE_STRUCT(CrushLs::Request, (), (node))

struct CrushClassLs {
  static constexpr std::string_view cmdstring =
    "osd crush class ls";
  static constexpr std::string_view prefix = "osd crush class ls";
  static constexpr std::string_view help = "list all crush device classes";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushClassLs> {};
};
BOOST_DESCRIBE_STRUCT(CrushClassLs::Request, (), ())

struct CrushClassLsOsd {
  static constexpr std::string_view cmdstring =
    "osd crush class ls-osd "
    "name=class,type=CephString,goodchars=" CLASS_GOODCHARS;
  static constexpr std::string_view prefix = "osd crush class ls-osd";
  static constexpr std::string_view help =
    "list all osds belonging to the specific <class>";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushClassLsOsd> {
    std::string class_;
  };
};
BOOST_DESCRIBE_STRUCT(CrushClassLsOsd::Request, (), (class_))

struct CrushGetDeviceClass {
  static constexpr std::string_view cmdstring =
    "osd crush get-device-class "
    "name=ids,type=CephString,n=N";
  static constexpr std::string_view prefix = "osd crush get-device-class";
  static constexpr std::string_view help =
    "get classes of specified osd(s) <id> [<id>...]";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushGetDeviceClass> {
    std::vector<std::string> ids;
  };
};
BOOST_DESCRIBE_STRUCT(CrushGetDeviceClass::Request, (), (ids))

struct CrushWeightSetLs {
  static constexpr std::string_view cmdstring =
    "osd crush weight-set ls";
  static constexpr std::string_view prefix = "osd crush weight-set ls";
  static constexpr std::string_view help = "list crush weight sets";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushWeightSetLs> {};
};
BOOST_DESCRIBE_STRUCT(CrushWeightSetLs::Request, (), ())

struct CrushWeightSetDump {
  static constexpr std::string_view cmdstring =
    "osd crush weight-set dump";
  static constexpr std::string_view prefix = "osd crush weight-set dump";
  static constexpr std::string_view help = "dump crush weight sets";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, CrushWeightSetDump> {};
};
BOOST_DESCRIBE_STRUCT(CrushWeightSetDump::Request, (), ())

struct GetRequireMinCompatClient {
  static constexpr std::string_view cmdstring =
    "osd get-require-min-compat-client";
  static constexpr std::string_view prefix = "osd get-require-min-compat-client";
  static constexpr std::string_view help =
    "get the minimum client version we will maintain compatibility with";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, GetRequireMinCompatClient> {};
};
BOOST_DESCRIBE_STRUCT(GetRequireMinCompatClient::Request, (), ())

struct ErasureCodeProfileGet {
  static constexpr std::string_view cmdstring =
    "osd erasure-code-profile get "
    "name=name,type=CephString,goodchars=[A-Za-z0-9-_.]";
  static constexpr std::string_view prefix = "osd erasure-code-profile get";
  static constexpr std::string_view help = "get erasure code profile <name>";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, ErasureCodeProfileGet> {
    std::string name;
  };
};
BOOST_DESCRIBE_STRUCT(ErasureCodeProfileGet::Request, (), (name))

struct ErasureCodeProfileLs {
  static constexpr std::string_view cmdstring = "osd erasure-code-profile ls";
  static constexpr std::string_view prefix = "osd erasure-code-profile ls";
  static constexpr std::string_view help = "list all erasure code profiles";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, ErasureCodeProfileLs> {};
};
BOOST_DESCRIBE_STRUCT(ErasureCodeProfileLs::Request, (), ())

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

struct BlocklistLs {
  static constexpr std::string_view cmdstring = "osd blocklist ls";
  static constexpr std::string_view prefix = "osd blocklist ls";
  static constexpr std::string_view help = "show blocklisted clients";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, BlocklistLs> {};
};
BOOST_DESCRIBE_STRUCT(BlocklistLs::Request, (), ())

struct BlacklistLs {
  static constexpr std::string_view cmdstring = "osd blacklist ls";
  static constexpr std::string_view prefix = "osd blacklist ls";
  static constexpr std::string_view help = "show blacklisted clients";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = MonCommand::FLAG_DEPRECATED;

  struct Request : RequestBase<Request, BlacklistLs> {};
};
BOOST_DESCRIBE_STRUCT(BlacklistLs::Request, (), ())

struct PoolLs {
  static constexpr std::string_view cmdstring =
    "osd pool ls "
    "name=detail,type=CephChoices,strings=detail,req=false "
    "name=show_rule_names,type=CephBool,req=false "
    "name=show_all,type=CephBool,req=false";
  static constexpr std::string_view prefix = "osd pool ls";
  static constexpr std::string_view help =
    "list pools (with `detail` and --show-rule-names, render the "
    "CRUSH rule by name in the text output, and add a "
    "`crush_rule_name` field to the JSON output)";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, PoolLs> {
    std::optional<std::string> detail{};
    std::optional<bool> show_rule_names{};
    std::optional<bool> show_all{};
  };
};
BOOST_DESCRIBE_STRUCT(PoolLs::Request, (), (detail, show_rule_names, show_all))

struct PoolGet {
  static constexpr std::string_view cmdstring =
    "osd pool get "
    "name=pool,type=CephPoolname "
    "name=var,type=CephChoices,strings=all"
    "|allow_ec_optimizations"
    "|allow_ec_overwrites"
    "|bulk"
    "|cache_min_evict_age"
    "|cache_min_flush_age"
    "|cache_target_dirty_high_ratio"
    "|cache_target_dirty_ratio"
    "|cache_target_full_ratio"
    "|compression_algorithm"
    "|compression_max_blob_size"
    "|compression_min_blob_size"
    "|compression_mode"
    "|compression_required_ratio"
    "|crimson_allow_pg_merge"
    "|crush_rule"
    "|csum_max_block"
    "|csum_min_block"
    "|csum_type"
    "|deep_scrub_interval"
    "|dedup_cdc_chunk_size"
    "|dedup_chunk_algorithm"
    "|dedup_tier"
    "|ec_coding_shard_count"
    "|ec_data_shard_count"
    "|eio"
    "|erasure_code_profile"
    "|fast_read"
    "|fingerprint_algorithm"
    "|hashpspool"
    "|hit_set_count"
    "|hit_set_fpp"
    "|hit_set_grade_decay_rate"
    "|hit_set_period"
    "|hit_set_search_last_n"
    "|hit_set_type"
    "|min_read_recency_for_promote"
    "|min_size"
    "|min_write_recency_for_promote"
    "|nodeep-scrub"
    "|nodelete"
    "|nopgchange"
    "|noscrub"
    "|nosizechange"
    "|num_zones"
    "|pct_update_delay"
    "|pg_autoscale_bias"
    "|pg_autoscale_mode"
    "|pg_num"
    "|pg_num_max"
    "|pg_num_min"
    "|pgp_num"
    "|read_ratio"
    "|recovery_op_priority"
    "|recovery_priority"
    "|replica"
    "|scrub_max_interval"
    "|scrub_min_interval"
    "|scrub_priority"
    "|size"
    "|supports_omap"
    "|target_max_bytes"
    "|target_max_objects"
    "|target_size_bytes"
    "|target_size_ratio"
    "|use_gmt_hitset"
    "|write_fadvise_dontneed";
  static constexpr std::string_view prefix = "osd pool get";
  static constexpr std::string_view help = "get pool parameter <var>";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, PoolGet> {
    std::string pool;
    std::string var;
  };
};
BOOST_DESCRIBE_STRUCT(PoolGet::Request, (), (pool, var))

struct PoolGetQuota {
  static constexpr std::string_view cmdstring =
    "osd pool get-quota "
    "name=pool,type=CephPoolname ";
  static constexpr std::string_view prefix = "osd pool get-quota";
  static constexpr std::string_view help =
    "obtain object or byte limits for pool";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, PoolGetQuota> {
    std::string pool;
  };
};
BOOST_DESCRIBE_STRUCT(PoolGetQuota::Request, (), (pool))

struct PoolApplicationGet {
  static constexpr std::string_view cmdstring =
    "osd pool application get "
    "name=pool,type=CephPoolname,req=false "
    "name=app,type=CephString,req=false "
    "name=key,type=CephString,req=false";
  static constexpr std::string_view prefix = "osd pool application get";
  static constexpr std::string_view help =
    "get value of key <key> of application <app> on pool <poolname>";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, PoolApplicationGet> {
    std::optional<std::string> pool{};
    std::optional<std::string> app{};
    std::optional<std::string> key{};
  };
};
BOOST_DESCRIBE_STRUCT(PoolApplicationGet::Request, (), (pool, app, key))

struct PoolStretchShow {
  static constexpr std::string_view cmdstring =
    "osd pool stretch show "
    "name=pool,type=CephPoolname";
  static constexpr std::string_view prefix = "osd pool stretch show";
  static constexpr std::string_view help =
    "show all the stretch related information for the pool";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, PoolStretchShow> {
    std::string pool;
  };
};
BOOST_DESCRIBE_STRUCT(PoolStretchShow::Request, (), (pool))

struct Utilization {
  static constexpr std::string_view cmdstring = "osd utilization";
  static constexpr std::string_view prefix = "osd utilization";
  static constexpr std::string_view help = "get basic pg distribution stats";
  static constexpr std::string_view module = "osd";
  static constexpr std::string_view perm = "r";
  static constexpr uint64_t flags = 0;  // MonCommand::FLAG_NONE

  struct Request : RequestBase<Request, Utilization> {};
};
BOOST_DESCRIBE_STRUCT(Utilization::Request, (), ())

/// Every definition in this header, in MonCommands.h order.
using All = boost::mp11::mp_list<
  PgMap, Stat, Dump, Info, Tree, TreeFrom, Ls, GetMap, GetCrushMap, GetMaxOsd,
  LsTree, Find, Metadata, CountMetadata, Versions, NumaStatus, Map, LsPools,
  CrushRuleList, CrushRuleLs, CrushRuleLsByClass, CrushRuleDump, CrushDump,
  CrushGetTunable, CrushShowTunables, CrushTree, CrushLs, CrushClassLs,
  CrushClassLsOsd, CrushGetDeviceClass, CrushWeightSetLs, CrushWeightSetDump,
  GetRequireMinCompatClient, ErasureCodeProfileGet, ErasureCodeProfileLs,
  SetFlag, BlocklistLs, BlacklistLs, PoolLs, PoolGet, PoolGetQuota,
  PoolApplicationGet, PoolStretchShow, Utilization>;

} // namespace ceph::mon::cmd::osd
