import json,glob,sys
th=dict(eye=10,ext=40,uln=30,pen=0.6)
for f in sorted(glob.glob('/tmp/bt/hp/out/anim_*.log')):
    g=f.split('anim_')[1][:-4]; bad=[]; n=0
    for l in open(f):
        if l.startswith('ACT'):
            n+=1; p=l.split(' ',2); w=json.loads(p[2].rsplit('}',1)[0]+'}'); fl=[]
            if w['eye']<th['eye']: fl.append('eye%.0f'%w['eye'])
            if w['ext']>th['ext']: fl.append('ext%.0f'%w['ext'])
            if w['uln']>th['uln']: fl.append('uln%.0f'%w['uln'])
            if w['pen']>th['pen']: fl.append('pen%.1f'%w['pen'])
            if fl: bad.append(p[1]+':'+','.join(fl))
    base=[b for b in bad if '_v' not in b.split(':')[0]]
    print(g,n,'flagged',len(bad)); print('   '+' '.join(base))
