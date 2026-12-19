"""An independent camera timing and occlusion suite for game.py.

The camera path and reference images are not available to the recorder.
"""
import random
from math import sin, cos, pi
from PIL import ImageDraw
import game


def motion(case, j):
    def coast(a, b):
        return min(max(0., j-a), b-a)

    def ease(a, b):
        t=coast(a,b)/(b-a)
        return t*t*(3-2*t)

    # All times here are in 30 Hz input intervals. The reference has an
    # additional render halfway through every interval.
    if case=='pivot':
        return (-52+14*coast(4.25,15.65)-18*coast(18.36,25.18)+9*coast(29.8,36.33),
                -3+5*sin(j*.13),2,86,(.21,2.08,1.82))
    if case=='tilt':
        return (8*cos(j*.19), -16+9*coast(3.75,9.71)-13*coast(14.3,18.55)+7*coast(23,29.95),
                7*sin(j*.16),107,(.2,2.2,-.45))
    if case=='snapback':
        return (26-20*coast(4.06,12.18)+19*coast(12.18,20.45)-16*coast(22.66,32.84),
                10+8*cos(.19*j),7*sin(j*.08),108,(1.1,2.36,0))
    if case=='ease':
        return (20+158*ease(2.3,13.4)-207*ease(14.8,28.65)+91*ease(29.3,39.2),
                5+8*cos(j*.15),-5*sin(.2*j),91,(.1,2.07,0))
    if case=='roll':
        return (-45+7.3*j,8*cos(.21*j),19*sin(.32*j),99,(0,1.71,0))
    if case=='aisle':
        return (13*sin(j*.12),3-6*cos(j*.31),1.6*sin(j*.2),98,
                (.9*cos(.37*j),1.85,7.4-.38*j))
    if case=='crowd':
        return (26+12*j-61*sin(.28*j), 8*cos(j*.21), 7*sin(.19*j),100,
                (2.15*sin(.23*j),1.71,4.72-.278*j))
    if case=='fork':
        return (64-1.7*j,0,0,78,(-1.89+.078*j,1.42,5.07-.36*j))
    raise ValueError(case)


class Depot(game.Renderer):
    def make(self):
        rng=random.Random(59307)
        b=self.box
        b(0,-.21,0,92,.4,92,'829298',1)
        for line in (-1,1):
            b(line*1.5,.0,0,.074,.012,60,'efba4b',3)
            for i in range(-19,20):
                b(line*1.66,.0,i*1.16,.18,.012,.33,'dedfd8')
        for n in range(24):
            angle=2*pi*n/24
            h=rng.randrange(6,14)
            hue=rng.choice(['547474','3f5467','825551','42717b','4e6b87'])
            b(0,h*.5,-19.6,5.1,h,2.6,hue,0,angle)
            for level in range(1,h,3):
                b(0,level,-18.27,4.7,.8,.12,'1f323f',0,angle)
                for pane in range(-2,3):
                    b(pane*.85,level,-18.18,.76,.66,.12,
                      rng.choice(['467186','324553','f5d999','7ba8af']),2,angle)
            b(0,h+.15,-19.6,5.1,.3,3.4,'343c49',0,angle)
        for n in range(12):
            r=n*pi/6
            b(0,8.2,0,.27,.35,31,'425461',0,r)
            b(0,7.91,-9,.12,.22,5,'e5fff0',3,r)
            b(0,4.,-14.8,.4,8.,.5,'243850',0,r)
        for s in (-1,1):
            for row in range(-4,5):
                z=row*2.44
                for col in range(4):
                    w=rng.uniform(1.3,2.6)
                    h=rng.uniform(.74,4.18)
                    x=s*(6.04+col*2.56)
                    tag=rng.choice(['63867f','80804f','df7b3b','345379','976357'])
                    b(x,h*.5,z,w,h,2.22,tag,1)
                    for dz in (-1,1):
                        b(x,h*.48,z+dz*1.108,w*.42,.23,.09,'ffedc4',2)
                    for t in (-1,1):
                        b(x+t*.36*w,h*.52,z,.075,h*1.05,2.27,'233848')
                    b(x,h+.04,z,w,.12,2.23,'536e84')
            for i in range(-7,8):
                z=i*1.28
                b(s*3.46,.65,z,.18,1.3,.18,'193041')
                b(s*3.46,1.26,z,.21,.16,.21,'f1d58d',3)
                if i%3==0:
                    b(s*3.7,2.55,z,.15,5.1,.22,'424e50')
                    b(s*3.7,3.55,z,1.18,.8,.14,'23937d')
                    for t in (-1,1):
                        b(s*3.7,3.55,z+t*.086,.72,.19,.07,'efefdb',3)
            for y in (.31,1.16):
                b(s*3.46,y,0,.07,.095,18,'e7a941')
            b(s*3.7,5.1,0,.22,.34,20,'334755')

    def drone(self):
        self.box(0,0,0,1.16,.43,.49,'d6ce49',1)
        self.box(0,.03,0,.65,.16,.54,'202d4f',1)
        self.box(0,0,0,.33,1.23,.34,'335442',2)
        self.box(0,.61,0,1.8,.12,.74,'e8eddb',2)


def overlay(im,case,i,w,h):
    if case in ('tilt','fork'):
        return
    u=w/1000
    d=ImageDraw.Draw(im,'RGBA')
    d.rounded_rectangle([w-199*u,17*u,w-19*u,66*u],11*u,fill='#24202aca',outline='#ffffff9e')
    d.text((w-176*u,41*u),f'GATE   {1+i//22}     {i%17:02}',font=game.font(round(18*u)),anchor='lm',fill='#fff1cb')
    x=w*.5
    y=h*.5
    for s in (-1,1):
        d.line((x+s*4*u,y,x+s*11*u,y),fill='white',width=2)
        d.line((x,y+s*4*u,x,y+s*11*u),fill='#f6f2bb',width=2)
    if case=='ease':
        return
    x=w*(.48+.042*sin(i*.072))
    y=h*(.83+.02*sin(i*.16))
    d.polygon([(x-80*u,h),(x-36*u,y+15*u),(x+42*u,y+2*u),(x+110*u,h)],fill='#253341')
    d.rounded_rectangle([x-34*u,y-12*u,x+31*u,y+30*u],9*u,fill='#40618b',outline='#9ddccd',width=2)
    d.ellipse((x-7*u,y+2*u,x+7*u,y+16*u),fill='#edbd57')


if __name__=='__main__':
    game.profile=motion
    game.Renderer=Depot
    game.draw_instruments=overlay
    game.simple_cases={}
    game.detailed_cases={k:(1024,576,41) for k in
                         ('pivot','tilt','snapback','ease','roll','aisle','crowd','fork')}
    game.main()
