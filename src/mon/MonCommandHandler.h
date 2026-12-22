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

/**
 * The exits a monitor command ladder has.  Each value names one of the
 * jumps/returns that the ladders used to express with `goto` and `return`.
 */
enum class CommandResult {
  // preprocess phase
  reply,               // old `goto reply`: send ss/rdata and return true
  handled,             // old `return true`: the branch already replied
  not_handled,         // old `return false`: go on to the prepare phase
  // prepare phase
  reply_no_propose,    // old `goto reply_no_propose`
  update,              // old `goto update`
  wait,                // old `goto wait`
  proposed,            // old `return true`: handler queued wait_for_commit itself
  nothing_to_propose,  // old `return false`
};

/**
 * One monitor command, or a group of commands that share a body.  The
 * handler is created for one command and thrown away afterwards.
 */
class MonCommandHandler {
public:
  virtual ~MonCommandHandler() = default;

  /// Runs the command.  The result names the exit the old ladder branch took.
  virtual CommandResult handle() = 0;
};
