"""
The Python CLI is the oracle for the typed
C++ command definitions (src/mon/OSDCommandDefs.h).

For every command that has a definition, `get_command_descriptions
--request-fields` reports the members of its C++ Request (name, JSON kind,
optional, repeated).  This test builds command lines from the signature,
runs them through the real ceph_argparse.validate_command(), and checks
that the keys and the JSON types that Python produces are the ones the
Request writes.
"""

import json
import os
import unittest

from ceph_argparse import validate_command, parse_json_funcsigs


def run_helper(what):
    ceph_bin = os.environ.get('CEPH_BIN', ".")
    with os.popen(ceph_bin + "/get_command_descriptions --" + what) as f:
        return f.read()


SIGDICT = parse_json_funcsigs(run_helper("all"), 'cli')
DEFS = json.loads(run_helper("request-fields"))


class Arg:
    def __init__(self, word):
        self.name = None
        self.type = None
        self.optional = False
        self.repeated = False
        self.choices = []
        for kv in word.split(','):
            key, _, val = kv.partition('=')
            if key == 'name':
                self.name = val
            elif key == 'type':
                self.type = val
            elif key == 'req':
                self.optional = (val == 'false')
            elif key == 'n':
                self.repeated = (val != '1')
            elif key == 'strings':
                self.choices = val.split('|')


def parse_cmdstring(cmdstring):
    """Returns (prefix words, [(Arg, after_separator)])."""
    prefix = []
    args = []
    after_sep = False
    for word in cmdstring.split(' '):
        if not word:
            continue
        if word == '--':
            after_sep = True
        elif '=' in word:
            args.append((Arg(word), after_sep))
        else:
            prefix.append(word)
    return prefix, args


def sample_value(arg, index=0):
    if arg.type == 'CephChoices':
        return arg.choices[index % len(arg.choices)]
    if arg.type in ('CephInt', 'CephOsdName'):
        return str(index + 1)
    if arg.type == 'CephFloat':
        return '1.5'
    if arg.type == 'CephPgid':
        return '1.%x' % index
    return 'x%d' % index


def command_line(cmdstring, with_optionals, one_element=False):
    """A command line that gives every required argument, and every
    optional one as well when with_optionals is true.  A list argument gets
    two values when with_optionals is true, one otherwise or when
    one_element is true.  Returns the words and the names of the arguments
    that the line gives."""
    prefix, args = parse_cmdstring(cmdstring)
    words = list(prefix)
    named = []
    given = []
    for arg, after_sep in args:
        if arg.optional and not with_optionals:
            continue
        given.append(arg.name)
        count = 2 if (arg.repeated and with_optionals and not one_element) else 1
        if arg.type == 'CephBool':
            named.append('--' + arg.name.replace('_', '-'))
        elif after_sep:
            for i in range(count):
                named += ['--' + arg.name.replace('_', '-'), sample_value(arg, i)]
        else:
            words += [sample_value(arg, i) for i in range(count)]
    return words + named, given


def kind_of(value):
    # bool is a subclass of int: test it first
    if isinstance(value, bool):
        return 'boolean'
    if isinstance(value, int):
        return 'integer'
    if isinstance(value, float):
        return 'floating'
    if isinstance(value, str):
        return 'string'
    return type(value).__name__


class TestRequestMatchesPython(unittest.TestCase):

    def test_there_are_definitions(self):
        self.assertTrue(DEFS, "no typed definitions: --request-fields is empty")

    def _check(self, definition, with_optionals):
        prefix = definition['prefix']
        fields = {f['name']: f for f in definition['fields']}
        words, given = command_line(definition['cmdstring'], with_optionals)
        line = ' '.join(words)
        got = validate_command(SIGDICT, words)
        self.assertNotIn(got, [{}, None], "Python rejects: " + line)

        self.assertEqual(prefix, got['prefix'], line)
        self.assertEqual(sorted(given), sorted(k for k in got if k != 'prefix'),
                         "keys Python sends for: " + line)
        for name in given:
            self.assertIn(name, fields,
                          "%s: Python sends '%s' but the Request has no such "
                          "member" % (prefix, name))
            f = fields[name]
            value = got[name]
            if f['repeated']:
                self.assertIsInstance(
                    value, list,
                    "%s: '%s' is a std::vector in C++ but Python sends a "
                    "scalar (%r) for: %s" % (prefix, name, value, line))
                kinds = {kind_of(v) for v in value}
                self.assertEqual({f['kind']}, kinds, "%s: '%s' elements" % (prefix, name))
            else:
                self.assertNotIsInstance(
                    value, list,
                    "%s: '%s' is a scalar in C++ but Python sends a list for: %s"
                    % (prefix, name, line))
                self.assertEqual(f['kind'], kind_of(value),
                                 "%s: '%s' JSON type, for: %s" % (prefix, name, line))
        # members that the line did not give must be optional or repeated
        for name, f in fields.items():
            if name not in given:
                self.assertTrue(f['optional'] or f['repeated'],
                                "%s: required member '%s' is missing from the "
                                "line that gives all required arguments"
                                % (prefix, name))

    def test_required_arguments_only(self):
        for d in DEFS:
            with self.subTest(prefix=d['prefix']):
                self._check(d, with_optionals=False)

    def test_all_arguments(self):
        for d in DEFS:
            with self.subTest(prefix=d['prefix']):
                self._check(d, with_optionals=True)

    def test_a_list_with_one_element_is_still_a_list(self):
        for d in DEFS:
            for f in d['fields']:
                if not f['repeated']:
                    continue
                with self.subTest(prefix=d['prefix'], member=f['name']):
                    # an optional list is only given when asked for
                    words, _ = command_line(d['cmdstring'], with_optionals=True,
                                            one_element=True)
                    got = validate_command(SIGDICT, words)
                    self.assertIsInstance(got.get(f['name']), list)


if __name__ == '__main__':
    unittest.main()
