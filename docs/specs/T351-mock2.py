# Mock-ups only: 40x25 text cells, one colour per cell on black, characters 8x8 -> everything here can be drawn by the installer with its own character set
import sys
from PIL import Image, ImageDraw
R,OUT=sys.argv[1],sys.argv[2]
FONT=open(R+'/vendor/gideon/roms/chars.bin','rb').read()
P=[(0,0,0),(255,255,255),(104,55,43),(112,164,178),(111,61,134),(88,141,67),(53,40,121),(184,199,111),(111,79,37),(67,57,0),(154,103,89),(68,68,68),(108,108,108),(154,210,132),(108,94,181),(149,149,149)]
WH,CY,GR,YE,DK,MD,LG,BL,GY=1,3,5,7,11,12,13,14,15
G={'T':["11111","00100","00100","00100","00100","00100","00100"],'R':["11110","10001","10001","11110","10100","10010","10001"],'X':["10001","10001","01010","00100","01010","10001","10001"],
'6':["01110","10000","10000","11110","10001","10001","01110"],'4':["00010","00110","01010","10010","11111","00010","00010"]}
CHK=[0,1,3,6,0xCC,0x78,0x30,0]
class S:
    def __init__(s): s.im=Image.new('RGB',(320,200)); s.d=s.im.load()
    def cell(s,x,y,rows,c,inv=False):
        for j in range(8):
            for i in range(8):
                b=(rows[j]>>(7-i))&1
                if inv: b^=1
                s.d[x*8+i,y*8+j]=P[c] if b else (0,0,0)
    def t(s,x,y,txt,c=GY,inv=False):
        for ch in txt:
            assert x<38,(txt,x)
            if ch=='~': s.cell(x,y,CHK,c)
            else: s.cell(x,y,FONT[ord(ch)*8:ord(ch)*8+8],c,inv)
            x+=1
    def r(s,y,txt,c=GY): s.t(38-len(txt),y,txt,c)
    def fill(s,x0,x1,y,c):
        for x in range(x0,x1): s.cell(x,y,[255]*8,c)
    def big(s,x0,y0,c,pw,ph,on):       # x0,y0 in pixels; one dot = pw x ph pixels, on = lit lines of a dot
        x=x0
        for ch in "TRX64":
            for j,row in enumerate(G[ch]):
                for i,b in enumerate(row):
                    if b=='1':
                        for yy in range(on):
                            for xx in range(pw): s.d[x+i*pw+xx,y0+j*ph+yy]=P[c]
            x+=6*pw
    def tall(s,x,y,txt,c):             # inverted letters of double height
        for ch in txt:
            g=FONT[ord(ch)*8:ord(ch)*8+8]
            s.cell(x,y,[g[k//2] for k in range(8)],c,True); s.cell(x,y+1,[g[4+k//2] for k in range(8)],c,True); x+=1
def bar5(s):                            # the bar with two lines more above and below: two shapes of our own
    s.fill(3,38,5,BL)
    for x in range(3,38): s.cell(x,4,[0]*6+[255]*2,BL); s.cell(x,6,[255]*2+[0]*6,BL)
def logo(s,v):
    if v=='A':
        s.big(48,4,WH,8,4,3); bar5(s); s.t(13,5,"MultiCore 0.4.0",BL,True)
    elif v=='B':
        s.big(24,12,WH,4,4,4); s.fill(19,38,2,BL)
        s.fill(19,38,2,BL); s.fill(19,38,3,BL); s.tall(20,2,"M U L T I C O R E",BL); s.t(19,4,"The multi-core host",MD)
    else:
        s.big(48,4,WH,8,4,4); bar5(s); s.t(4,5,"MULTICORE",BL,True); s.t(38-16,5,"Installer 0.4.0",BL,True)
def frame(s,step,name,frac,v='A',warn=False):
    logo(s,v)
    s.t(3,8,name,YE if warn else WH)
    if step: s.r(8,"Step %d / 9"%step,CY)
    X0,X1,Y=24,303,80
    for x in range(X0-1,X1+2): s.d[x,Y-1]=s.d[x,Y+8]=P[GY]
    for y in range(Y-1,Y+9): s.d[X0-2,y]=s.d[X1+2,y]=P[GY]
    w=int(280*frac); e=min(280,(w+15)//8*8)
    for x in range(w):
        for y in range(8): s.d[X0+x,Y+y]=P[GR]
    for x in range(w,e):
        for y in range(8):
            if (x//2+y//2)%2: s.d[X0+x,Y+y]=P[GR]
def foot(s,txt): s.t(3,24,txt,MD)
def ans(s,y,items,sel):
    for i,(a,b) in enumerate(items):
        c=GR if i==sel else GY
        if i==sel: s.t(3,y+i,"~",GR)
        s.t(5,y+i,a,c); s.r(y+i,b,c)
KEYS="CRSR select   RETURN next   F1 back"
def p1(v='A'):
    s=S(); frame(s,1,"Where to install?",.02,v)
    ans(s,12,[("SD card","/SD    3.2 GB free"),("SanDisk Ultra","/USB0  7.9 GB free"),("Kingston DT","/USB1   58 GB free")],1)
    s.t(3,16,"A folder MultiCore is made on it,  "); s.t(3,17,"for cores, their ROMs and saves.")
    s.t(3,19,"The backup of your firmware goes to"); s.t(3,20,"the same medium. Your own files on"); s.t(3,21,"it are not touched."); foot(s,KEYS); return s
def p2():
    s=S(); frame(s,2,"Where to keep settings?",.04)
    ans(s,12,[("MultiCore folder","SanDisk Ultra"),("Flash","in the machine")],0)
    s.t(3,15,"In the folder they move with the"); s.t(3,16,"medium and spare the flash chip."); s.t(3,18,"These are MultiCore's settings."); s.t(3,19,"Those of your firmware stay as they"); s.t(3,20,"are, and the backup has them too."); foot(s,KEYS); return s
def p3():
    s=S(); frame(s,3,"What starts at power-on?",.06)
    ans(s,12,[("Your old firmware","Commodore 1.2.1"),("Boot menu","MultiCore 0.4.0")],0)
    s.t(3,15,"With the old firmware the machine"); s.t(3,16,"starts as you know it. Hold the C="); s.t(3,17,"key at power-on for the boot menu."); s.t(3,19,"You can change this at any time:"); s.t(3,20,"boot menu, F8 System."); foot(s,KEYS); return s
def p4():
    s=S(); frame(s,4,"Copy the cores?",.08)
    ans(s,12,[("Yes, all of them","22 cores, 77 MB"),("No","get them with F5")],0)
    s.t(3,15,"Found beside this file:"); s.t(3,16,"C128, C264, VIC-20, PET, Amiga,",WH); s.t(3,17,"Amiga 1200, Atari 800, 15 more",WH)
    s.t(3,19,"Not copied, for another FPGA: 2"); s.t(3,21,"F5 in the boot menu loads cores"); s.t(3,22,"from the net later."); foot(s,KEYS); return s
def p5():
    s=S(); frame(s,5,"Ready to install",.10)
    for i,(a,b) in enumerate([("Medium","SanDisk Ultra (/USB0)"),("Settings","MultiCore folder"),("Power-on","Commodore 1.2.1"),("Cores","22, 77 MB"),("Backup","firmware and settings")]):
        s.t(3,12+i,a,MD); s.t(13,12+i,b,WH)
    s.t(3,18,"Keep your old update file at hand.")
    s.t(3,20,"This writes the flash. The warranty",YE); s.t(3,21,"of Gideon and Commodore ends.",YE)
    s.t(3,23,"~ Cancel",GR); s.t(16,23,"Install"); return s
def done(s,y,rows):
    for i,(st,a,b) in enumerate(rows):
        c={'d':GY,'n':WH,'w':MD}[st]
        if st=='d': s.t(3,y+i,"~",GR)
        if st=='n': s.t(3,y+i,">",CY)
        s.t(5,y+i,a,c); s.r(y+i,b,CY if st=='n' else c)
def p6():
    s=S(); frame(s,6,"Saving your firmware",.24)
    done(s,12,[('n',"Backup","2.1 / 4.2 MB"),('w',"Copy the cores","77 MB"),('w',"Write the flash","4.4 MB")])
    s.t(3,16,"To /USB0/MultiCore/cores:"); s.t(3,17,"backup_20261228.cor",WH); s.t(3,19,"Start it from the boot menu, or"); s.t(3,20,"restore it there with R."); s.t(3,22,"The flash is not written yet."); foot(s,"MENU button cancels"); return s
def p7():
    s=S(); frame(s,7,"Copying the cores",.55)
    done(s,12,[('d',"Backup","checked"),('n',"Copy the cores","9 / 22"),('w',"Write the flash","4.4 MB")])
    s.t(3,16,"Now: Commodore 128",WH); s.t(3,17,"c128.cor, 3.6 MB"); s.t(3,19,"Every file is read back and"); s.t(3,20,"compared."); s.t(3,22,"The flash is not written yet."); foot(s,"MENU button cancels"); return s
def p8():
    s=S(); frame(s,8,"Writing the flash",.88)
    done(s,12,[('d',"Backup","checked"),('d',"Copy the cores","22 / 22"),('n',"Write the flash","212 / 410")])
    s.t(3,16,"DO NOT SWITCH OFF!",YE); s.t(3,18,"Recovery program"); s.r(18,"verified",GR); s.t(3,19,"Application",WH); s.r(19,"writing",CY); s.t(3,20,"Bitstream",MD); s.r(20,"waiting",MD)
    s.t(3,22,"Each part is read back and checked."); return s
def p9():
    s=S(); frame(s,9,"Installed",1)
    done(s,12,[('d',"Backup","checked"),('d',"Copy the cores","22 / 22"),('d',"Write the flash","verified")])
    s.t(3,16,"The machine switches off by itself."); s.t(3,17,"Then switch it on again."); s.t(3,19,"It starts Commodore 1.2.1."); s.t(3,20,"Hold C= for the boot menu.",WH); s.t(3,22,"Way back: R on the backup, in F3."); return s
def sheet(ims,cols,fn,caps):
    n=(len(ims)+cols-1)//cols; W,H=336,222; k=Image.new('RGB',(W*cols+16,H*n+16),(70,70,78))
    for i,m in enumerate(ims): k.paste(m.im,(16+i%cols*W,20+i//cols*H))
    k=k.resize((k.width*2,k.height*2),0); d=ImageDraw.Draw(k)
    for i,c in enumerate(caps): d.text((32+i%cols*W*2,20+i//cols*H*2),c,fill=(255,255,255),font_size=16)
    k.save(OUT+'/'+fn)
sheet([p1('A'),p1('B'),p1('C')],3,'logos.png',["A","B","C"])
sheet([p1(),p2(),p3(),p4(),p5(),p6(),p7(),p8(),p9()],3,'steps.png',["Schritt %d"%i for i in range(1,10)])

# the same nine pages as a Petmate workspace, with our own characters as its font (typing works as with the C64's lower case set)
import json
def petmate(pages,names,fn):
    bits=[[0]*8 for _ in range(256)]
    def put(c,g): bits[c]=list(g); bits[c+128]=[b^255 for b in g]
    for c in range(32,64): put(c,FONT[c*8:c*8+8])
    for c in range(65,91): put(c,FONT[c*8:c*8+8]); put(c-64,FONT[(c+32)*8:(c+32)*8+8])
    for c,a in ((0,64),(27,91),(29,93),(0x64,95)): put(c,FONT[a*8:a*8+8])
    put(0x7A,CHK)
    code={}
    for c in list(range(32,64))+list(range(0,32))+list(range(64,256)):
        if any(bits[c]) or c==32: code.setdefault(tuple(bits[c]),c)
    free=[c for c in list(range(0x5B,0x64))+list(range(0x65,0x7A))+list(range(0x7B,0x80))+list(range(0xDB,0xE4))+list(range(0xE5,0xFA))+list(range(0xFB,0x100))]
    fbs=[]
    for m,name in zip(pages,names):
        fb=[]
        for y in range(25):
            row=[]
            for x in range(40):
                g=[];col=set()
                for j in range(8):
                    b=0
                    for i in range(8):
                        v=m.d[x*8+i,y*8+j]; b=b*2+(v!=(0,0,0))
                        if v!=(0,0,0): col.add(v)
                    g.append(b)
                assert len(col)<2,(name,x,y)
                g=tuple(g)
                if g not in code: code[g]=free.pop(0); bits[code[g]]=list(g)
                row.append({"code":code[g],"color":P.index(col.pop()) if col else GY})
            fb.append(row)
        fbs.append({"width":40,"height":25,"backgroundColor":0,"borderColor":0,"charset":"custom_1","name":name,"framebuf":fb})
    flat=[b for g in bits for b in g]
    for m,f in zip(pages,fbs):                                  # read back: the workspace gives the same picture
        for y in range(200):
            for x in range(320):
                c=f["framebuf"][y//8][x//8]; on=flat[c["code"]*8+y%8]>>(7-x%8)&1
                assert (P[c["color"]] if on else (0,0,0))==m.d[x,y]
    order=ORDER
    json.dump({"version":2,"screens":list(range(len(fbs))),"framebufs":fbs,"customFonts":{"custom_1":{"name":"MC-Installer","font":{"bits":flat,"charOrder":order}}}},open(fn,"w"))
    print(len(free),"codes free",sorted(set(order))==list(range(256)))
ORDER=list(range(256))
petmate([p1(),p2(),p3(),p4(),p5(),p6(),p7(),p8(),p9()],["1_where_to_install","2_settings","3_power_on","4_cores","5_ready","6_saving","7_copying","8_flash","9_installed"],OUT+"/T351-installer-2.petmate")
