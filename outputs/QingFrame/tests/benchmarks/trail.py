"""Fresh woodland test suite. Motion, geometry, overlays and lighting differ from
the urban and harbor suites. Uses game.py's isolated command line and scorer.
"""
from math import sin, cos, pi
import random
from PIL import Image, ImageDraw
import game

def camera(mode,j):
    t=j/30.
    if mode=='run':
        return 12*sin(t*6),-7+2*sin(t*15),2*cos(t*9),91,(.68*sin(t*4),2.31+.12*sin(19*t),9.2-13.7*t)
    if mode=='pines':
        return 124*sin(4.55*t-1.),-2+17*sin(9*t),11*sin(6*t),103,(1.04*sin(t*5),2.32,4.4*cos(4*t))
    if mode=='crossing':
        return 90-22*t,4+2.45*cos(t*7),3*sin(t*9),89,(.3*cos(t*3),1.8,6.7-10.3*t)
    if mode=='trailzoom':
        return -48+85*t,6+12*cos(7*t),3,82-42*sin(t*pi)**6,(-.8,2.25,-3.1)
    if mode=='slalom':
        return 26*sin(8*t)-12,1+4*cos(6*t),9*sin(8*t),107,(1.56*cos(8*t),1.72,9.1-15.4*t)
    if mode=='mist':
        return 15+329*t,-4+14*sin(8*t),-9*sin(6*t),86,(-.67,2.03,-2.12+3*t)
    raise ValueError(mode)

class Trail(game.Renderer):
    def tree(self,x,z,r,h,tint,n):
        # The rotated, faceted rings avoid a field of identical flat sprites.
        self.box(x,h*.29,z,.14*r,h*.58,.16*r,'745540')
        angle=(x+z)*.47
        for k in range(3):
            def ring(level,size):
                return [(x+r*size*cos(angle+j*2*pi/n),h*level,z+r*size*sin(angle+j*2*pi/n)) for j in range(n)]
            bottom=ring(.23+.2*k,1.-.245*k)
            top=ring(.69+.175*k,.095*(3-k))
            for j in range(n):
                self.quad((bottom[j-1],top[j-1],top[j],bottom[j]),tint)
            angle+=.46

    def make(self):
        rng=random.Random(5271901)
        b=self.box
        b(0,-.35,0,141,.65,141,'779151')
        b(0,-.046,0,6.25,.1,131,'b28a6a',1)
        for side in [-1,1]:
            for row in range(4):
                for k in range(34):
                    x=side*(6.8+5.3*row+rng.uniform(-1.8,1.8))
                    z=(k-16.5)*2.5+rng.uniform(-1.,1.)
                    self.tree(x,z,rng.uniform(1.03,2.8),rng.uniform(5.,15.5),
                              rng.choice(['224e38','30613e','216047','426730','7d932f','ad6836']),rng.randint(5,8))
            for n in range(-19,20):
                x,z=side*3.36,n*2.35
                b(x,.62,z,.20,1.24,.2,'765142')
                b(x,1.08,z,.22,.19,.22,'ffe5c5')
                b(x,.44,z+.98,.1,.094,2.4,'c79b64')
                b(x,.9,z+.98,.117,.108,2.4,'b4825d')
                for _ in range(3):
                    w=side*rng.uniform(3.6,4.9)
                    b(w,.2,z+rng.uniform(-1.,1.),rng.uniform(.3,1.),rng.uniform(.2,.85),.4,rng.choice(['8baa58','c6a446','6b7a39']))
            for n in range(-4,5):
                x,z=side*2.92,n*7.25-3
                b(x,1.64,z,.078,3.28,.08,'394347')
                b(x,2.57,z,.84,.75,.101,'206087' if n%2 else 'ecb435')
                b(x,2.57,z,.48,.082,.135,'ffffd8',3)
                b(x-.19*side,2.65,z,.085,.19,.144,'ffffd8',3)
                b(x-.19*side,2.49,z,.085,.19,.144,'ffffd8',3)
            for z in (-14.,12.):
                b(side*3.54,2.55,z,.44,5.1,.41,'704734')
                b(side*1.8,4.64,z,4.24,.47,.51,'415166')
                for n in range(6):
                    b((n+.5)*.6*side,4.43,z,.2,.42,.56,'fbe48e',3)
        for n in range(47):
            b(rng.uniform(-2.87,2.87),.007,rng.uniform(-22.,22.),rng.uniform(.042,.17),.01,rng.uniform(.06,.2),'886043')

    def drone(self):
        self.box(0,.82,-5.5,.93,.58,.62,'276583')
        self.box(0,.7,-5.5,1.44,.12,.7,'e5eee8',3)
        for x in (-.43,.43):self.box(x,.88,-5.09,.16,.16,.215,'f58653',3)
    def render(self,mode,t,overlay=True):
        img=super().render(mode,t,False)
        if mode=='mist':
            a=super().render(mode,t-.136,False)
            b=super().render(mode,t+.136,False)
            img=Image.blend(img,Image.blend(a,b,.5),.54)
            img=Image.blend(img,Image.new('RGB',img.size,'#99acb5'),.32)
        return img

def instruments(im,mode,i,w,h):
    if mode=='crossing':return
    d=ImageDraw.Draw(im,'RGBA')
    k=w/1280.
    # Small semi-transparent gauge, changing numerals and a camera-relative bar.
    d.rounded_rectangle((w-k*190,k*26,w-k*22,k*96),round(13*k),fill='#132829ac',outline='#ffffffe0')
    d.text((w-168*k,42*k),'LAP   02   /  03',font=game.font(round(17*k)),anchor='lm',fill='#fff1cd')
    d.text((w-168*k,72*k),f'{round(105+35*cos(.12*i)):3d} km/h',font=game.font(round(23*k)),anchor='lm',fill='white')
    if mode=='mist':return
    x,y=w*.5,h*.49
    d.line((x-9*k,y,x+9*k,y),'#ffffff',max(1,round(k*2)))
    d.line((x,y-9*k,x,y+9*k),'#ffffff',max(1,round(k*2)))
    x=w*(.5+.041*cos(.11*i))
    y=h*(.911+.013*sin(.21*i))
    d.polygon([(x-228*k,h),(x-174*k,y),(x-101*k,y-7*k),(x+58*k,y-12*k),(x+186*k,y-2*k),(x+214*k,h)],'#13313b')
    d.rounded_rectangle((x-96*k,y-32*k,x+96*k,y+20*k),round(k*13),fill='#354855',outline='#def1f4',width=max(1,round(k*3)))
    d.line((x-78*k,y,x+33*k*sin(i*.08)+38*k,y),'#efae50',round(k*8))

if __name__=='__main__':
    game.profile=camera
    game.Renderer=Trail
    game.draw_instruments=instruments
    game.simple_cases={}
    game.detailed_cases=dict(run=(960,540,36),pines=(1280,720,39),crossing=(1366,768,30),
                             trailzoom=(1280,720,31),slalom=(1280,720,34),mist=(1280,720,30))
    game.main()
