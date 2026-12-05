import re, sys
data = open(sys.argv[1], "rb").read()
seen = set()
for enc, pat in (("utf-16-be", rb"(?:\x00[\x20-\x7e]){4,}"), ("utf-16-le", rb"(?:[\x20-\x7e]\x00){4,}")):
    for m in re.finditer(pat, data):
        s = m.group().decode(enc)
        if re.search(r"(?i)hex|firmware|mpr|bot\d|rqr|\.bin|\.json|\.xml|bolt|dfu", s) and s not in seen:
            seen.add(s); print(enc, hex(m.start()), s)
