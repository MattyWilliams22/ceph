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

#ifndef CEPH_MON_COMMAND_CHARS_H
#define CEPH_MON_COMMAND_CHARS_H

/*
 * Character classes used in command signatures.  They live here, and not in
 * MonCommands.h, because MonCommands.h has no include guard and is expanded
 * more than once, while the typed command definitions (OSDCommandDefs.h) need
 * the same text.
 *
 * Keep this file to plain #define lines: the docs generator
 * (doc/_ext/ceph_commands.py) runs it through a C preprocessor written in
 * Python.
 */

#define DEFAULT_GOODCHARS "[A-Za-z0-9-_.]"
#define FS_NAME_GOODCHARS DEFAULT_GOODCHARS
#define CLASS_GOODCHARS DEFAULT_GOODCHARS

#endif // CEPH_MON_COMMAND_CHARS_H
