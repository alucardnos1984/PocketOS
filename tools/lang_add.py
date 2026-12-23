#!/usr/bin/env python3
"""Add strings to the catalogues embedded in the firmware.

The language packs that `gen_lang.py embed` reads are not kept in this
repository, so `components/aos_ui/aos_lang_embedded.c` is the only copy of
the English texts. This adds entries to one of its blobs, in the
same format, without regenerating the rest:

    python tools/lang_add.py _sistema "Reloj de ajedrez" en="Chess clock"

PocketOS is English only since Beta 1.1 (docs/I18N.md), so "en" is the only
blob left to add to.

The key is the Spanish string exactly as it appears between the quotes in the
C source. A key the blob already has is left alone (and reported), so running
it twice changes nothing.
"""
import argparse
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EMBEDDED = os.path.join(REPO, "components", "aos_ui", "aos_lang_embedded.c")


def c_escape(s):
    return s.replace("\\", "\\\\").replace('"', '\\"')


def blob_bounds(text, lang, catalog):
    name = "blob_%s_%s_lang" % (lang, re.sub(r"[^A-Za-z0-9]", "_", catalog))
    m = re.search(r"static const char %s\[\] =\n(.*?);\n" % re.escape(name), text, re.S)
    if not m:
        return None
    return m.start(1), m.end(1), name


def has_key(body, key):
    return ('    "%s\\t' % c_escape(key)) in body


def add(text, lang, catalog, key, value):
    b = blob_bounds(text, lang, catalog)
    if not b:
        raise SystemExit("no blob for %s / %s in %s" % (lang, catalog, EMBEDDED))
    start, end, name = b
    body = text[start:end]
    if has_key(body, key):
        return text, False
    line = '    "%s\\t%s\\n"\n' % (c_escape(key), c_escape(value))
    # Prepended: the loader reads every line, order does not matter, and the
    # blob's last line carries no trailing newline in the C source.
    return text[:start] + line + text[start:], True


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("catalog", help='"_sistema" or an app id such as "aos.chessclock"')
    ap.add_argument("key", help="the Spanish source string")
    ap.add_argument("values", nargs="+", help='lang=text, e.g. en="Chess clock"')
    ap.add_argument("--file", default=EMBEDDED)
    args = ap.parse_args(argv)

    with open(args.file, encoding="utf-8") as f:
        text = f.read()
    changed = False
    for v in args.values:
        if "=" not in v:
            raise SystemExit("expected lang=text, got %r" % v)
        lang, value = v.split("=", 1)
        if "\t" in value or "\n" in value or "\t" in args.key or "\n" in args.key:
            raise SystemExit("tabs and newlines cannot go in a catalogue line")
        text, did = add(text, lang, args.catalog, args.key, value)
        print("%s %s: %s" % (lang, args.catalog, "added" if did else "already there"))
        changed |= did
    if changed:
        with open(args.file, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
