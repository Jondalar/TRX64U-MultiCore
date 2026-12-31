import json
import os
B=os.environ['PRJXRAY_DB']+'/artix7/'     # a checkout of prjxray-db
g=json.load(open(B+'xc7a50t/tilegrid.json'))
p=json.load(open(B+'xc7a50tcsg324-1/part.json'))
print(p.keys())
tot={}
gr=p['global_clock_regions']
for half in ('top','bottom'):
    for row,rv in gr[half]['rows'].items():
        for bus,bv in rv['configuration_buses'].items():
            n=sum(c['frame_count'] for c in bv['configuration_columns'].values())
            tot[bus]=tot.get(bus,0)+n
            print(half,row,bus,len(bv['configuration_columns']),n, [c['frame_count'] for c in bv['configuration_columns'].values()] if bus!='BLOCK_RAM' else '')
print(tot, sum(tot.values()))
# neighbours of CFG_CENTER_MID, in rows of X0Y0
import collections
ic=g['CFG_CENTER_MID_X46Y32']
cols=collections.OrderedDict()
for t,v in sorted(g.items(), key=lambda x:x[1]['grid_x']):
    if v.get('clock_region')=='X0Y0' and v.get('bits'):
        for k,b in v['bits'].items():
            cols.setdefault((v['grid_x'],b['baseaddr'],k,b['frames']),collections.Counter())[v['type']]+=1
for k,c in cols.items(): print(k,dict(c))
