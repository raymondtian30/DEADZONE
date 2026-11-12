# usage: ed.py file  (reads pairs from stdin: blocks separated by lines "<<<<", "====", ">>>>")
import sys
p = sys.argv[1]; s = open(p).read(); spec = sys.stdin.read()
n = 0
for blk in spec.split('<<<<\n')[1:]:
    old, new = blk.split('\n====\n', 1)
    new = new.split('\n>>>>', 1)[0]
    if s.count(old) != 1:
        print('FAIL count', s.count(old), repr(old[:70])); sys.exit(1)
    s = s.replace(old, new); n += 1
open(p, 'w').write(s); print('ok', n, p)
