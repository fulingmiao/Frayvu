"""A separate scene and camera suite, created after the 1.1 renderer was frozen.
Same CLI and metrics as game.py. Use a separate empty output directory.
"""
from math import sin, cos, pi
import random
from PIL import Image,ImageDraw
import game

def motion(case,j):
    t=j/30.
    if case=='quay':
        return -100+348*t, -9+2*sin(t*13), 4*sin(t*6), 85, (.2,3.65,-.3)
    if case=='reversal':
        return 90*sin(5.5*t-.9), -2+16*cos(7*t), -7*sin(13*t), 107, (.5,3.1,.9)
    if case=='sidewalk':
        return 10+32*t, -6, 1.4*sin(15*t), 79, (-3.9+7.2*t,3.45+.13*cos(19*t),-1.9)
    if case=='spray':
        return 193*t-98, -1+8*sin(7*t), 3+10*sin(t*7), 95, (2.4*cos(t*4),3.9,2.4*sin(t*4))
    if case=='beacon':
        return -15+40*t, 10*sin(t*4), 0, 101-51*sin(pi*t)**2, (.2,3.85,2.1)
    if case=='crane':
        return -13, 35*sin(6*t-.5), -4+12*t, 98, (-1.1,4.4-t,-1.5)
    raise KeyError(case)

class Port(game.Renderer):
    def make(self):
        rng=random.Random(81751)
        b=self.box
        b(0,-.4,0,164,.75,164,'3c93a6')
        # A raised wooden pier and railings with gaps on both sides.
        for i in range(65):
            z=i*.57-18
            b(0,.91,z,10,.46,.55,rng.choice(['967158','b29174','be9d81','a3775a']))
            for x in [-4.6,4.6]:
                if i%5==2:
                    b(x,1.35,z,.22,2.75,.22,'483831')
                    b(x,2.64,z,.26,.19,.26,'ecbf6c')
        for x in [-4.6,4.6]:
            for y in [1.67,2.30]:b(x,y,0,.1,.12,36.5,'574033')
        for i in range(32):
            r=rng.uniform(22,38)
            a=i*360/32
            h=rng.uniform(3.,8.)
            b(0,h/2,-r,6,h,6,'cad6ce',2,a)
            b(0,h,-r,6.35,.27,6.33,'663e36',0,a)
            b(-1,h*.61,-r+3.05,3.1,h*.37,.12,'427381',0,a)
            for j in range(3):
                b(-2.32+j*1.12,h*.61,-r+3.15,.09,h*.39,.08,'e2e7da',0,a)
            if i%6==0:
                b(1.2,6,-r,1.6,11.9,1.6,'ece6cc',0,a)
                b(1.2,10,-r,1.68,1,1.68,'d94831',0,a)
                b(1.2,12,-r,2.4,.27,2.4,'394653',0,a)
                b(1.2,12.8,-r,1.38,1.4,1.38,'ffb052',3,a)
                b(1.2,13.58,-r,2,.22,2,'9a442b',0,a)
            for j in range(3):
                b(0,.49+j*.98,-r+6.,4.2,.9,2.1,rng.choice(['bb4227','e2aa55','20586a','238578']),2,a)
        for x in [-8,9]:
            for z in [-13,6]:
                b(x,5,z,.48,10,.47,'e48535')
                b(x,10,z,6.4,.43,.58,'e48535')
                for d in [-2.,1.4]:
                    b(x+d,8,z,.07,4,.08,'34434a')
                b(x-.3,5.6,z,3.6,.8,1.3,'d5b475',2)
        # Several near, thin occluders and a tilted row of bright signs.
        for s in [-1,1]:
            b(s*3.87,3.,-4.7,.18,4.,.18,'31404d')
            b(s*3.87,4.63,-4.7,1.6,.67,.15,'e96f3c')
            b(s*3.87,4.65,-4.60,1.05,.15,.05,'fff0b9',3)

    def render(self,mode,t,overlay=True):
        picture=super().render(mode,t,False)
        if mode=='spray':
            # A short shutter integrates three independent nearby render times.
            a=super().render(mode,t-.095,False)
            b=super().render(mode,t+.095,False)
            picture=Image.blend(picture,Image.blend(a,b,.5),.55)
        return picture

def instruments(im,case,i,w,h):
    d=ImageDraw.Draw(im,'RGBA')
    if case=='crane':return
    d.rounded_rectangle((w-238,24,w-18,79),10,fill='#163239a0',outline='#ffffff94')
    d.text((w-222,51),'N   %03d°    /    %02d'%(round(motion(case,i*.5)[0])%360,60-i//2),
        font=game.font(20),anchor='lm',fill='#fff0d3')
    d.ellipse((w//2-8,h//2-8,w//2+8,h//2+8),outline='#efffff',width=2)
    d.ellipse((w//2-2,h//2-2,w//2+2,h//2+2),fill='#15272f')
    if case=='spray':
        for j in range(65):
            x=(3929*j-21*i)%w
            y=(927*j+28*i)%h
            d.line((x,y,x-8,y+19),fill='#eefaff96',width=2)
    if case in ('sidewalk','beacon'):
        x=w*.59+26*sin(i*.19)
        y=h-32+14*cos(i*.12)
        d.rounded_rectangle((x-130,y-51,x+120,y+70),14,fill='#202a34',outline='#53656d',width=3)
        d.ellipse((x-47,y-82,x+24,y-12),fill='#293441',outline='#e7c485',width=4)
        d.line((x-13,y-47,x-12+28*sin(i*.17),y-48-28*cos(i*.17)),fill='#fcb056',width=3)

if __name__=='__main__':
    game.Renderer=Port
    game.profile=motion
    game.draw_instruments=instruments
    game.simple_cases={}
    game.detailed_cases={mode:(1280,720,30) for mode in
        ('quay','reversal','sidewalk','spray','beacon','crane')}
    game.main()
