import sys,struct
REG={0:'CRC',1:'FAR',2:'FDRI',3:'FDRO',4:'CMD',5:'CTL0',6:'MASK',7:'STAT',8:'LOUT',9:'COR0',10:'MFWR',11:'CBC',12:'IDCODE',13:'AXSS',14:'COR1',16:'WBSTAR',17:'TIMER',19:'RBCRC',22:'BOOTSTS',24:'CTL1',31:'BSPI'}
CMD={0:'NULL',1:'WCFG',2:'MFW',3:'LFRM',4:'RCFG',5:'START',6:'RCAP',7:'RCRC',8:'AGHIGH',9:'SWITCH',10:'GRESTORE',11:'SHUTDOWN',12:'GCAPTURE',13:'DESYNC',15:'IPROG',16:'CRCC',17:'LTIMER',18:'BSPI_READ'}
d=open(sys.argv[1],'rb').read()
lim=int(sys.argv[2]) if len(sys.argv)>2 else 60
p=0
while True:
    p=d.find(b'\xaa\x99\x55\x66',p)
    if p<0: break
    q=p+4; ev=[]; reg=None; far=None; nf=0; end=None; tot={}
    while q+4<=len(d):
        w=struct.unpack('>I',d[q:q+4])[0]; q+=4
        t=w>>29
        if t==1:
            op=(w>>27)&3; r=(w>>13)&0x1f; n=w&0x7ff
            if op==0:
                if ev and ev[-1][0]=='NOP': ev[-1][1]+=1
                else: ev.append(['NOP',1])
                continue
            reg=r
        elif t==2:
            op=(w>>27)&3; n=w&0x7ffffff
        elif w==0xffffffff: continue
        else: ev.append(['?%08x'%w,q]); break
        data=d[q:q+4*n]; q+=4*n
        name=REG.get(reg,str(reg))
        if op==2:
            if n==0: continue
            if name=='FDRI': ev.append(['FDRI',n,n/101.0,'zero' if not any(data) else 'data'])
            else:
                v=struct.unpack('>I',data[:4])[0]
                ev.append([name, CMD.get(v,hex(v)) if name=='CMD' else hex(v)]+([n] if n>1 else []))
                if name=='CMD' and v==13: break
    fd=sum(e[1] for e in ev if e[0]=='FDRI')
    if fd>1000:
        from collections import Counter
        print('sync@%x end@%x bytes %d  FDRI words %d = %.2f frames in %d writes; counts %s'%(p,q,q-p,fd,fd/101,sum(e[0]=='FDRI' for e in ev),dict(Counter(e[0]+(':'+e[1] if e[0]=='CMD' else '') for e in ev))))
        if len(ev)>2*lim: 
            for e in ev[:lim]: print('  ',*e)
            print('   ...'); 
            for e in ev[-lim:]: print('  ',*e)
        else:
            for e in ev: print('  ',*e)
    p=max(q,p+4)
