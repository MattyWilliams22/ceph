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
 * Tests of mon/MonCommandDef.h:
 *
 *   - a Request's described members agree with its signature string
 *   - Request -> JSON -> cmdmap_from_json -> cmd_getval gives the values back
 *
 * The sample definitions below exercise every kind.  The tests named
 * "Real..." run over the definitions of mon/OSDCommandDefs.h (`osd::All`),
 * so a command that is added to that list is checked without a new test.
 */

#include <algorithm>
#include <cstdint>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "gtest/gtest.h"

#include <boost/mp11/algorithm.hpp>

#include "common/ceph_json.h"
#include "common/cmdparse.h"
#include "mon/MonCommandDef.h"
#include "mon/OSDCommandDefs.h"

using namespace ceph::mon::cmd;
using ceph::common::bad_cmd_get;
using ceph::common::cmd_getval;

namespace sample {

// Same shape as `osd set`: a list argument and an optional bool.
struct SetFlag {
  static constexpr std::string_view cmdstring =
    "osd set "
    "name=key,type=CephChoices,strings=full|pause|noup,n=N "
    "name=yes_i_really_mean_it,type=CephBool,req=false";
  static constexpr std::string_view prefix = "osd set";

  struct Request : RequestBase<Request, SetFlag> {
    std::vector<std::string> key;
    std::optional<bool> yes_i_really_mean_it{};
  };
};
BOOST_DESCRIBE_STRUCT(SetFlag::Request, (), (key, yes_i_really_mean_it))

// Every kind in one command, including a keyword argument name ("class"),
// a float, an osd name and a "--" separator.
struct Mixed {
  static constexpr std::string_view cmdstring =
    "osd sample thing "
    "name=pool,type=CephPoolname "
    "name=osd,type=CephOsdName "
    "name=weight,type=CephFloat,range=0.0 "
    "name=pg_num,type=CephInt,range=0,req=false "
    "name=ratio,type=CephFloat,req=false "
    "name=ids,type=CephString,n=N,req=false "
    "-- "
    "name=class,type=CephString,goodchars=[A-Za-z0-9-_.],req=false "
    "name=bulk,type=CephBool,req=false";
  static constexpr std::string_view prefix = "osd sample thing";

  struct Request : RequestBase<Request, Mixed> {
    std::string pool;
    int64_t osd = 0;
    double weight = 0;
    std::optional<int64_t> pg_num{};
    std::optional<double> ratio{};
    std::vector<std::string> ids{};
    std::optional<std::string> class_{};
    std::optional<bool> bulk{};
  };
};
BOOST_DESCRIBE_STRUCT(Mixed::Request, (), (pool, osd, weight, pg_num, ratio,
                                           ids, class_, bulk))

} // namespace sample

namespace {

// ---- signature parser -----------------------------------------------------

struct SigArg {
  std::string name;
  std::string type;
  bool optional = false;
  bool repeated = false;
};

std::vector<std::string> split(std::string_view s, char sep)
{
  std::vector<std::string> out;
  size_t pos = 0;
  while (pos <= s.size()) {
    size_t end = s.find(sep, pos);
    if (end == std::string_view::npos) {
      end = s.size();
    }
    if (end > pos) {
      out.emplace_back(s.substr(pos, end - pos));
    }
    pos = end + 1;
  }
  return out;
}

std::string prefix_of(std::string_view sig)
{
  std::string out;
  for (const auto& w : split(sig, ' ')) {
    if (w == "--" || w.find('=') != std::string::npos) {
      break;
    }
    out += (out.empty() ? "" : " ") + w;
  }
  return out;
}

std::vector<SigArg> args_of(std::string_view sig)
{
  std::vector<SigArg> out;
  for (const auto& w : split(sig, ' ')) {
    if (w == "--" || w.find('=') == std::string::npos) {
      continue;  // prefix word or separator
    }
    SigArg a;
    for (const auto& kv : split(w, ',')) {
      // split at the first '=' only: goodchars=[A-Za-z0-9-_.=] contains one
      auto eq = kv.find('=');
      if (eq == std::string::npos) {
        ADD_FAILURE() << "segment without '=' in " << w;
        continue;
      }
      auto key = kv.substr(0, eq);
      auto val = kv.substr(eq + 1);
      if (key == "name") {
        a.name = val;
      } else if (key == "type") {
        a.type = val;
      } else if (key == "req") {
        a.optional = (val == "false");
      } else if (key == "n") {
        a.repeated = (val != "1");
      }
    }
    out.push_back(std::move(a));
  }
  return out;
}

Kind kind_of_type(const std::string& type)
{
  if (type == "CephInt" || type == "CephOsdName") {
    return Kind::integer;
  }
  if (type == "CephFloat") {
    return Kind::floating;
  }
  if (type == "CephBool") {
    return Kind::boolean;
  }
  return Kind::string;
}

const char* kind_name(Kind k)
{
  switch (k) {
  case Kind::string: return "string";
  case Kind::integer: return "integer";
  case Kind::floating: return "floating";
  case Kind::boolean: return "boolean";
  }
  return "?";
}

// Returns one line per disagreement; empty means the Request matches.
template <class D>
std::vector<std::string> compare_with_signature(std::string_view sig)
{
  std::vector<std::string> bad;
  if (prefix_of(sig) != D::prefix) {
    bad.push_back("prefix: signature has '" + prefix_of(sig) +
                  "', definition has '" + std::string(D::prefix) + "'");
  }
  auto args = args_of(sig);
  auto fields = fields_of<typename D::Request>();
  if (args.size() != fields.size()) {
    bad.push_back("argument count: signature has " +
                  std::to_string(args.size()) + ", Request describes " +
                  std::to_string(fields.size()));
  }
  for (size_t i = 0; i < std::min(args.size(), fields.size()); ++i) {
    const auto& a = args[i];
    const auto& f = fields[i];
    std::string where = "argument " + std::to_string(i + 1) + " ('" + a.name + "'): ";
    if (a.name != f.name) {
      bad.push_back(where + "Request member is '" + f.name + "'");
    }
    if (kind_of_type(a.type) != f.kind) {
      bad.push_back(where + a.type + " means " + kind_name(kind_of_type(a.type)) +
                    ", Request member is " + kind_name(f.kind));
    }
    // A list is "optional" by being empty, so req=false on an n=N argument
    // needs no std::optional (see MonCommandDef.h).
    if (!a.repeated && a.optional != f.optional) {
      bad.push_back(where + (a.optional ? "req=false but the member is not a "
                                          "std::optional"
                                        : "required but the member is a "
                                          "std::optional"));
    }
    if (a.repeated != f.repeated) {
      bad.push_back(where + (a.repeated ? "n=N but the member is not a vector"
                                        : "single value but the member is a "
                                          "vector"));
    }
  }
  return bad;
}

// ---- round trip helpers -----------------------------------------------------

cmdmap_t to_cmdmap(const std::string& json)
{
  cmdmap_t m;
  std::stringstream ss;
  EXPECT_TRUE(ceph::common::cmdmap_from_json({json}, &m, ss))
    << ss.str() << "  json: " << json;
  return m;
}

} // namespace

// ---- prefix and signature parsing ----------------------------------------------

TEST(MonCommandRequest, SignatureParsing)
{
  EXPECT_EQ("osd set", prefix_of(sample::SetFlag::cmdstring));
  auto a = args_of(sample::SetFlag::cmdstring);
  ASSERT_EQ(2u, a.size());
  EXPECT_EQ("key", a[0].name);
  EXPECT_TRUE(a[0].repeated);
  EXPECT_FALSE(a[0].optional);
  EXPECT_EQ("yes_i_really_mean_it", a[1].name);
  EXPECT_TRUE(a[1].optional);
  EXPECT_FALSE(a[1].repeated);

  // the '--' marker is not an argument and not part of the prefix
  EXPECT_EQ("osd sample thing", prefix_of(sample::Mixed::cmdstring));
  EXPECT_EQ(8u, args_of(sample::Mixed::cmdstring).size());
}

// ---- signature parity ---------------------------------------------------------

TEST(MonCommandRequest, SamplesMatchTheirSignatures)
{
  auto a = compare_with_signature<sample::SetFlag>(sample::SetFlag::cmdstring);
  EXPECT_TRUE(a.empty()) << ::testing::PrintToString(a);
  auto b = compare_with_signature<sample::Mixed>(sample::Mixed::cmdstring);
  EXPECT_TRUE(b.empty()) << ::testing::PrintToString(b);
}

// A check that cannot fail is not a check: feed it wrong signatures.
TEST(MonCommandRequest, DetectsMismatches)
{
  using D = sample::SetFlag;
  auto has = [](const std::vector<std::string>& v, std::string_view needle) {
    for (const auto& s : v) {
      if (s.find(needle) != std::string::npos) {
        return true;
      }
    }
    return false;
  };

  // a new argument that the Request does not have
  EXPECT_TRUE(has(compare_with_signature<D>(
    "osd set name=key,type=CephChoices,n=N "
    "name=yes_i_really_mean_it,type=CephBool,req=false "
    "name=extra,type=CephString,req=false"), "argument count"));
  // renamed argument
  EXPECT_TRUE(has(compare_with_signature<D>(
    "osd set name=keys,type=CephChoices,n=N "
    "name=yes_i_really_mean_it,type=CephBool,req=false"), "Request member is 'key'"));
  // list versus scalar
  EXPECT_TRUE(has(compare_with_signature<D>(
    "osd set name=key,type=CephChoices "
    "name=yes_i_really_mean_it,type=CephBool,req=false"), "vector"));
  // optional versus required
  EXPECT_TRUE(has(compare_with_signature<D>(
    "osd set name=key,type=CephChoices,n=N "
    "name=yes_i_really_mean_it,type=CephBool"), "std::optional"));
  // wrong JSON type: an int sent where the Request holds a bool
  EXPECT_TRUE(has(compare_with_signature<D>(
    "osd set name=key,type=CephChoices,n=N "
    "name=yes_i_really_mean_it,type=CephInt,req=false"), "CephInt means integer"));
  // wrong prefix
  EXPECT_TRUE(has(compare_with_signature<D>(
    "osd unset name=key,type=CephChoices,n=N "
    "name=yes_i_really_mean_it,type=CephBool,req=false"), "prefix"));
}

TEST(MonCommandRequest, FieldsOfReportsKinds)
{
  auto f = fields_of<sample::Mixed::Request>();
  ASSERT_EQ(8u, f.size());
  EXPECT_EQ("pool", f[0].name);
  EXPECT_EQ(Kind::string, f[0].kind);
  EXPECT_EQ(Kind::integer, f[1].kind);
  EXPECT_EQ(Kind::floating, f[2].kind);
  EXPECT_TRUE(f[3].optional);
  EXPECT_TRUE(f[5].repeated);
  EXPECT_EQ("class", f[6].name);   // class_ -> "class"
  EXPECT_EQ(Kind::boolean, f[7].kind);
}

// ---- JSON output --------------------------------------------------------------------

TEST(MonCommandRequest, ListIsAlwaysAnArray)
{
  sample::SetFlag::Request one{.key = {"noout"}};
  EXPECT_EQ(R"({"prefix":"osd set","key":["noout"],"format":"json"})",
            one.to_json("json"));

  sample::SetFlag::Request two{.key = {"noout", "nodown"},
                               .yes_i_really_mean_it = true};
  EXPECT_EQ(R"({"prefix":"osd set","key":["noout","nodown"],)"
            R"("yes_i_really_mean_it":true,"format":"json"})",
            two.to_json("json"));
}

TEST(MonCommandRequest, EmptyFormatLeavesOutTheKey)
{
  sample::SetFlag::Request r{.key = {"noout"}};
  EXPECT_EQ(R"({"prefix":"osd set","key":["noout"]})", r.to_json());
}

TEST(MonCommandRequest, EmptyOptionalsAndEmptyListsAreOmitted)
{
  sample::Mixed::Request r{.pool = "p", .osd = 3, .weight = 0.5};
  EXPECT_EQ(R"({"prefix":"osd sample thing","pool":"p","osd":3,"weight":0.5})",
            r.to_json());
}

TEST(MonCommandRequest, KeywordNamedMemberUsesPlainKey)
{
  sample::Mixed::Request r{.pool = "p", .osd = 0, .weight = 1,
                           .class_ = "ssd"};
  auto json = r.to_json();
  EXPECT_NE(std::string::npos, json.find(R"("class":"ssd")")) << json;
  EXPECT_EQ(std::string::npos, json.find("class_")) << json;
}

// Whole-number doubles must carry a '.', or the monitor reads them as ints.
TEST(MonCommandRequest, WholeDoublesKeepAFraction)
{
  sample::Mixed::Request r{.pool = "p", .osd = 0, .weight = 1.0,
                           .ratio = 5.0};
  auto json = r.to_json();
  EXPECT_NE(std::string::npos, json.find(R"("weight":1.0)")) << json;
  EXPECT_NE(std::string::npos, json.find(R"("ratio":5.0)")) << json;
}

TEST(MonCommandRequest, StringsAreEscaped)
{
  sample::Mixed::Request r{.pool = "a\"b\\c", .osd = 0, .weight = 1};
  auto m = to_cmdmap(r.to_json());
  std::string pool;
  ASSERT_TRUE(cmd_getval(m, "pool", pool));
  EXPECT_EQ("a\"b\\c", pool);
}

// ---- round trip -----------------------------------------------------------------------

TEST(MonCommandRequest, RoundTripAllKinds)
{
  sample::Mixed::Request r{.pool = "mypool",
                           .osd = 7,
                           .weight = 1.0,
                           .pg_num = 64,
                           .ratio = 0.96,
                           .ids = {"1", "2"},
                           .class_ = "ssd",
                           .bulk = true};
  auto m = to_cmdmap(r.to_json("json"));

  std::string s;
  int64_t i = 0;
  double d = 0;
  bool b = false;
  std::vector<std::string> v;

  ASSERT_TRUE(cmd_getval(m, "prefix", s));
  EXPECT_EQ("osd sample thing", s);
  ASSERT_TRUE(cmd_getval(m, "pool", s));
  EXPECT_EQ("mypool", s);
  ASSERT_TRUE(cmd_getval(m, "osd", i));
  EXPECT_EQ(7, i);
  ASSERT_TRUE(cmd_getval(m, "weight", d));   // 1.0 must read back as a double
  EXPECT_DOUBLE_EQ(1.0, d);
  ASSERT_TRUE(cmd_getval(m, "pg_num", i));
  EXPECT_EQ(64, i);
  ASSERT_TRUE(cmd_getval(m, "ratio", d));
  EXPECT_DOUBLE_EQ(0.96, d);
  ASSERT_TRUE(cmd_getval(m, "ids", v));
  EXPECT_EQ((std::vector<std::string>{"1", "2"}), v);
  ASSERT_TRUE(cmd_getval(m, "class", s));
  EXPECT_EQ("ssd", s);
  ASSERT_TRUE(cmd_getval(m, "bulk", b));
  EXPECT_TRUE(b);
  ASSERT_TRUE(cmd_getval(m, "format", s));
  EXPECT_EQ("json", s);
}

TEST(MonCommandRequest, AbsentOptionalsAreAbsentInTheCmdmap)
{
  sample::Mixed::Request r{.pool = "p", .osd = 1, .weight = 2.5};
  auto m = to_cmdmap(r.to_json());
  EXPECT_EQ(m.end(), m.find("pg_num"));
  EXPECT_EQ(m.end(), m.find("ratio"));
  EXPECT_EQ(m.end(), m.find("ids"));
  EXPECT_EQ(m.end(), m.find("class"));
  EXPECT_EQ(m.end(), m.find("bulk"));
  EXPECT_EQ(m.end(), m.find("format"));
}

TEST(MonCommandRequest, ListWithOneElementStaysAList)
{
  sample::SetFlag::Request r{.key = {"noout"}};
  auto m = to_cmdmap(r.to_json());
  std::vector<std::string> v;
  ASSERT_TRUE(cmd_getval(m, "key", v));   // throws bad_cmd_get for a scalar
  EXPECT_EQ(1u, v.size());
}

// ---- Raw ---------------------------------------------------------------------------------

TEST(MonCommandRequest, RawKeepsJsonTypes)
{
  Raw raw{"osd pool create",
          {{"pool", std::string("mypool")},
           {"pg_num", int64_t{8}},
           {"bulk", true},
           {"size_as_text", std::string("8")},
           {"ratio", 2.0},
           {"names", std::vector<std::string>{"a"}}}};
  auto m = to_cmdmap(raw.to_json("json"));
  int64_t i = 0;
  std::string s;
  bool b = false;
  double d = 0;
  std::vector<std::string> v;
  ASSERT_TRUE(cmd_getval(m, "pg_num", i));
  EXPECT_EQ(8, i);
  ASSERT_TRUE(cmd_getval(m, "bulk", b));
  EXPECT_TRUE(b);
  ASSERT_TRUE(cmd_getval(m, "size_as_text", s));   // a string stays a string
  EXPECT_EQ("8", s);
  ASSERT_TRUE(cmd_getval(m, "ratio", d));
  EXPECT_DOUBLE_EQ(2.0, d);
  ASSERT_TRUE(cmd_getval(m, "names", v));
  EXPECT_EQ(1u, v.size());
  EXPECT_THROW(cmd_getval(m, "pool", i), bad_cmd_get);   // string, not int
}

// ---- run() --------------------------------------------------------------------------------

namespace {
struct FakeCluster {
  std::string seen;
  int rc = 0;
  std::string reply = "{}";
  std::string status = "";

  int mon_command(std::string&& cmd, ceph::buffer::list&&,
                  ceph::buffer::list* outbl, std::string* outs)
  {
    seen = std::move(cmd);
    outbl->append(reply);
    *outs = status;
    return rc;
  }
};
} // namespace

TEST(MonCommandRequest, RunFillsResult)
{
  FakeCluster c;
  c.rc = -2;
  c.reply = "out";
  c.status = "no such pool";
  auto r = run(c, sample::SetFlag::Request{.key = {"noout"}});
  EXPECT_EQ(R"({"prefix":"osd set","key":["noout"],"format":"json"})", c.seen);
  EXPECT_EQ(-2, r.rc);
  EXPECT_FALSE(r.ok());
  EXPECT_EQ("out", r.out);
  EXPECT_EQ("no such pool", r.status);

  c.rc = 0;
  EXPECT_TRUE(run(c, sample::SetFlag::Request{.key = {"noout"}}, nullptr));
  EXPECT_EQ(R"({"prefix":"osd set","key":["noout"]})", c.seen);
}

// ---- encode_json fit ---------------------------------------------------------------------

// A Request has dump(Formatter*), so the generic encode_json() of ceph_json.h
// accepts it as a nested object.  Written as a test so that an overload
// problem shows up as a compile error here and nowhere else.
TEST(MonCommandRequest, EncodeJsonNestsARequest)
{
  sample::SetFlag::Request r{.key = {"noout"}};
  ceph::JSONFormatter f(false);
  f.open_object_section("");
  encode_json("req", r, &f);
  f.close_section();
  std::ostringstream os;
  f.flush(os);
  EXPECT_EQ(R"({"req":{"prefix":"osd set","key":["noout"]}})", os.str());
}

// ---- real definitions (OSDCommandDefs.h) -------------------------------------------------

TEST(MonCommandRequest, RealEveryDefinitionMatchesItsSignature)
{
  boost::mp11::mp_for_each<ceph::mon::cmd::osd::All>([](auto def) {
    using D = decltype(def);
    auto bad = compare_with_signature<D>(D::cmdstring);
    EXPECT_TRUE(bad.empty()) << D::prefix << ": "
                             << ::testing::PrintToString(bad);
  });
}

TEST(MonCommandRequest, RealOsdSetRoundTrip)
{
  namespace osd = ceph::mon::cmd::osd;
  osd::SetFlag::Request r{.key = {"noout", "nodown"},
                          .yes_i_really_mean_it = true};
  EXPECT_EQ(R"({"prefix":"osd set","key":["noout","nodown"],)"
            R"("yes_i_really_mean_it":true,"format":"json"})",
            r.to_json("json"));

  auto m = to_cmdmap(r.to_json("json"));
  std::string s;
  std::vector<std::string> v;
  bool b = false;
  ASSERT_TRUE(cmd_getval(m, "prefix", s));
  EXPECT_EQ(std::string(osd::SetFlag::prefix), s);
  ASSERT_TRUE(cmd_getval(m, "key", v));
  EXPECT_EQ((std::vector<std::string>{"noout", "nodown"}), v);
  ASSERT_TRUE(cmd_getval(m, "yes_i_really_mean_it", b));
  EXPECT_TRUE(b);

  // one flag, no optional: a one-element list, and no bool
  osd::SetFlag::Request one{.key = {"noout"}};
  EXPECT_EQ(R"({"prefix":"osd set","key":["noout"]})", one.to_json());
}
