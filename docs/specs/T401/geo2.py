import json,re,collections
import os
B=os.environ['PRJXRAY_DB']+'/artix7/'     # a checkout of prjxray-db
g=json.load(open(B+'xc7a50t/tilegrid.json'))
def f(cr):
    c={}
    for t,v in g.items():
        if v.get('clock_region')==cr and v.get('bits'):
            for k,b in v['bits'].items():
                c.setdefault((v['grid_x'],b['baseaddr'],k),collections.Counter())[v['type']]+=1
    return c
for cr in ('X1Y0','X1Y1'):
    print(cr)
    for k,c in sorted(f(cr).items()): print(' ',k,dict(c))
# ICAP tile connections to INT
tc=json.load(open(B+'xc7a50t/tileconn.json'))
for t in tc:
    if 'CFG_CENTER_MID' in t['tile_types']:
        w=[p for p in t['wire_pairs'] if any('ICAP' in x for x in p)]
        print(t['tile_types'],t['grid_deltas'],len(w),w[:6])
