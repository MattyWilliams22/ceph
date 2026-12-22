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

#include <boost/mp11/list.hpp>

#include "mon/MonCommandHandler.h"
#include "mon/OSDMonitor.h"

/**
 * What the body of an OSDMonitor command handler can see.
 *
 * A handler body is the body of a branch of the old command ladder, edited
 * only as far as `goto` and `return` go.  Such a body uses the locals of the
 * ladder function and the members of OSDMonitor by their bare names, so this
 * class has a reference with the same name for each of them.  A call to an
 * OSDMonitor member function that a body makes is a one-line forwarder here.
 * A body that needs one that is missing fails to compile; add the forwarder,
 * and do not edit the body.
 *
 * It is a friend of OSDMonitor, which is how it reaches the private members.
 */
class OSDMonCommandEnv {
public:
  using State = OSDMonitor::PrepareCommandState;

  OSDMonCommandEnv(OSDMonitor& osdmon, MonOpRequestRef& op,
                   const cmdmap_t& cmdmap, State& s)
    : osdmon(osdmon),
      mon(osdmon.mon),
      paxos(osdmon.paxos),
      cct(osdmon.cct),
      osdmap(osdmon.osdmap),
      pending_inc(osdmon.pending_inc),
      op(op),
      cmdmap(cmdmap),
      ss(s.ss),
      rs(s.rs),
      rdata(s.rdata),
      err(s.err),
      f(s.f),
      prefix(s.prefix),
      osdid(s.osdid),
      osd_name(s.osd_name),
      osdid_present(s.osdid_present),
      migrate_pool_id(s.migrate_pool_id),
      migrate_undo(s.migrate_undo)
  {}

  // members of OSDMonitor, under the names the old code used
  OSDMonitor& osdmon;
  Monitor& mon;
  Paxos& paxos;
  CephContext* const cct;
  OSDMap& osdmap;
  OSDMap::Incremental& pending_inc;

  // the parameters and locals of the old ladder function
  MonOpRequestRef& op;
  const cmdmap_t& cmdmap;
  std::stringstream& ss;
  std::string& rs;
  ceph::buffer::list& rdata;
  int& err;
  boost::scoped_ptr<Formatter>& f;
  std::string& prefix;
  int64_t& osdid;
  std::string& osd_name;
  bool& osdid_present;
  int64_t& migrate_pool_id;
  std::optional<OSDMap::Incremental>& migrate_undo;

  // forwarders to OSDMonitor member functions
  bool prepare_set_flag(MonOpRequestRef op, int flag)
  {
    return osdmon.prepare_set_flag(op, flag);
  }
};

/**
 * The same for the handlers of the commands that OSDMonitor::preprocess_command
 * answers: the names are those of the parameters of preprocess_command_ladder.
 */
class OSDMonPreprocessEnv {
public:
  OSDMonPreprocessEnv(OSDMonitor& osdmon, MonOpRequestRef& op,
                      cmdmap_t& cmdmap, const std::string& prefix,
                      const std::string& format,
                      boost::scoped_ptr<Formatter>& f, int& r,
                      ceph::buffer::list& rdata, std::stringstream& ss,
                      std::stringstream& ds)
    : osdmon(osdmon),
      mon(osdmon.mon),
      cct(osdmon.cct),
      osdmap(osdmon.osdmap),
      op(op),
      cmdmap(cmdmap),
      prefix(prefix),
      format(format),
      f(f),
      r(r),
      rdata(rdata),
      ss(ss),
      ds(ds)
  {}

  // members of OSDMonitor, under the names the old code used
  OSDMonitor& osdmon;
  Monitor& mon;
  CephContext* const cct;
  OSDMap& osdmap;

  // the parameters of the old ladder function
  MonOpRequestRef& op;
  cmdmap_t& cmdmap;
  const std::string& prefix;
  const std::string& format;
  boost::scoped_ptr<Formatter>& f;
  int& r;
  ceph::buffer::list& rdata;
  std::stringstream& ss;
  std::stringstream& ds;

  // forwarders to OSDMonitor member functions
  int get_version_full(version_t ver, ceph::buffer::list& bl)
  {
    return osdmon.get_version_full(ver, bl);
  }
  int load_metadata(int osd, std::map<std::string, std::string>& m,
                    std::ostream* err)
  {
    return osdmon.load_metadata(osd, m, err);
  }
  int dump_osd_metadata(int osd, ceph::Formatter* f, std::ostream* err)
  {
    return osdmon.dump_osd_metadata(osd, f, err);
  }
  void count_metadata(const std::string& field, ceph::Formatter* f)
  {
    osdmon.count_metadata(field, f);
  }
  int parse_pgid(const cmdmap_t& cmdmap, std::stringstream& ss, pg_t& pgid,
                 std::optional<std::string> pgids = std::nullopt)
  {
    return osdmon.parse_pgid(cmdmap, ss, pgid, pgids);
  }
};

/// Base of every handler of a command answered by preprocess_command.
template <class... Defs>
class OSDMonPreprocessHandler : public MonCommandHandler,
                                public OSDMonPreprocessEnv {
public:
  using definitions = boost::mp11::mp_list<Defs...>;
  using OSDMonPreprocessEnv::OSDMonPreprocessEnv;
};

/**
 * Base of every OSDMonitor handler.  `Defs` are the definitions (from
 * OSDCommandDefs.h) of the commands the handler serves.  A handler that
 * serves several prefixes with one body lists all of them.  Naming the
 * definitions here is what ties a handler to them at compile time.
 */
template <class... Defs>
class OSDMonCommandHandler : public MonCommandHandler,
                             public OSDMonCommandEnv {
public:
  using definitions = boost::mp11::mp_list<Defs...>;
  using OSDMonCommandEnv::OSDMonCommandEnv;
};
