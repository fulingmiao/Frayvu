"""Render a known 60 Hz reference, test 30 -> 60 and grade only inserted samples.

This optional test uses Python, PyAV, NumPy, Pillow and ModernGL. No part of the
test or its dependencies is needed by the recorder. Windows with the Microsoft
YaHei font and an OpenGL 3.3 driver is required to generate the references.
"""
import argparse
import csv
import os
import random
import math
import subprocess
from functools import lru_cache
from pathlib import Path
from math import sin,cos,tan,radians,sqrt,pi
import av
import numpy as np
import moderngl as gl
from PIL import Image,ImageDraw,ImageFont

@lru_cache(maxsize=24)
def font(s,b=True):
    return ImageFont.truetype(os.path.join(os.environ['WINDIR'],'Fonts','msyh')+('bd' if b else '')+'.ttc',s)
def encode(p,frames,rate,crf=15,keyint=45):
    with av.open(str(p),'w') as file:
        stream=file.add_stream('libx264',rate=rate)
        stream.pix_fmt='yuv420p'
        stream.options={'preset':'veryfast','crf':str(crf),'g':str(keyint),'threads':'3'}
        for i,im in enumerate(frames):
            if i==0:stream.width,stream.height=im.size
            frame=av.VideoFrame.from_image(im)
            frame.pts=i
            for packet in stream.encode(frame):file.mux(packet)
        for packet in stream.encode():file.mux(packet)

def profile(case,i):
    t=i/30.
    if case=='dash': return -54+155*t+35*sin(11*t),-9+3*sin(13*t),2.2*sin(15*t),102,(2.4*cos(4*t+.4),3.4+.2*sin(8*t),2.6*sin(4*t+.4))
    if case=='scope': return -34+64*t,-5+9*sin(9*t),.7,96-46*sin(t*4.1)**4,(-.2,3.1,.65)
    if case=='whip': return 48+285*max(0,min(t-.18,.45))-167*max(0,t-.73),-4+14*sin(7.5*t),2.6*cos(t*5),102,(0,2.6,0)
    if case=='flyby': return -7+159*t,-6+5*sin(5*t),6+8*sin(t*5.7),88,(3.6*sin(t*7),2.35+.2*cos(t*9),-2.6*cos(t*5))
    if case=='lanes':return 8,-4+1.1*sin(t*8),.8*sin(5*t),85,(5.*t-2.7,2.85,2.2-t*5)
    if case=='storm':return -86+591*t,6,2,87,(0,2.95,0)
    raise KeyError(case)
detailed_cases={'dash':(1280,720,36),'scope':(1280,720,24),'whip':(1920,1080,33),'flyby':(1280,720,24),'lanes':(1280,720,22),'storm':(1280,720,21)}

simple_cases={name:(1280,720,60 if name=='flick' else 36 if name=='orbit' else 24)
              for name in ('orbit','flick','snap','pitch','close','walk')}

def rgb(s):
    return tuple(int(s[i:i+2],16)/255 for i in (0,2,4))
def R(y,p,r):
    y,p,r=map(radians,(y,p,r))
    a=np.array([[cos(y),0,-sin(y)],[0,1,0],[sin(y),0,cos(y)]])
    b=np.array([[1,0,0],[0,cos(p),-sin(p)],[0,sin(p),cos(p)]])
    c=np.array([[cos(r),-sin(r),0],[sin(r),cos(r),0],[0,0,1]])
    return a@b@c
def angles(mode,t):
    if mode=='orbit': return 12*t-8,-6,1,94,(0,3.25,0)
    if mode=='flick':
        d=t*.155
        return (122*sin(d)-14*cos(t*.07),-7+10*sin(d*1.39),3*sin(t*.23),100,
                (1.2*sin(t*.09),3.2+.09*cos(t*.47),1.1*cos(t*.09)))
    if mode=='snap': return 27*t,2+12*sin(t*.12),-3.2,112,(0,3.16,0)
    if mode=='walk':return 4*t,-6+3*sin(t*.09),0,78,(2*sin(t*.072),3.3+.11*sin(t*.3),1.1*cos(t*.09))
    if mode=='pitch':return 14*sin(t*.31),18*sin(t*.37),8*sin(t*.31),91,(0,3.0,0)
    if mode=='close':return 9.5*t,-7,0,74,(0,3.0,0)
    return 1.8*t,-7,0,105,(0,3.0,0)
class Renderer:
    def __init__(self,w,h,detailed=False,labels=False):
        self.detailed=detailed
        self.W=w;self.H=h
        self.ctx=c=gl.create_standalone_context()
        self.target=c.simple_framebuffer((w,h),components=4,samples=4)
        self.fbo=c.simple_framebuffer((w,h),components=4)
        self.prog=c.program(vertex_shader=r'''#version 330
in vec3 xyz;
in vec3 tone;
in vec3 norm;
in float material;
uniform mat4 clipper;
uniform vec3 offset;
out vec3 col;
out vec3 normal;
out vec3 world;
out float surface;
void main(){
    world=xyz+offset;gl_Position=clipper*vec4(world,1);
    col=tone;normal=norm;surface=material;
}
''',fragment_shader=r'''#version 330
in vec3 col; in vec3 normal;in vec3 world;in float surface;
uniform vec3 eye;
uniform mat4 light;
uniform sampler2D shadow;
out vec4 outc;
float rand2(vec2 x){vec3 u=fract(vec3(x.xyx)*.1033);u+=dot(u,u.yzx+33.33);return fract((u.x+u.y)*u.z);}
float grid(vec2 x, float width) {
    vec2 dx=fwidth(x);
    vec2 g=abs(fract(x-.5)-.5)/max(vec2(.00001),dx);
    return 1.-min(1.,min(g.x,g.y)/width);
}
void main(){
    vec3 n=normalize(normal);
    vec3 sun=normalize(vec3(.4,.85,-.35));
    float key=max(0.,dot(n,sun));
    float dist=length(eye-world);
    vec3 albedo=col;
#ifdef DETAILED

    vec2 p = abs(n.y)>.85 ? world.xz:vec2(world.x+world.z,world.y);
    float mip=length(fwidth(p));
    float detail=.2*(rand2(floor(p*36.))-.5)*clamp(1.-mip*6.,0.,1.)
            +.23*(rand2(floor(p*10.))-.5)*clamp(1.-mip*2.6,0.,1.);
    float seam=grid(p*vec2(3,6),1.)*clamp(1.-mip*5.,0.,1.);
    albedo*=1.+detail-.24*seam+.11*sin(p.x*6.)*sin(p.y*6.);
#endif
    if (surface>.5 && surface<1.5) {
        vec2 cell=world.xz*.64;
        albedo*=.94+.10*rand2(floor(cell));
        albedo*=1.-grid(cell,1.35)*.42;
        vec2 stripe=abs(world.xz);
        if(max(stripe.x,stripe.y)<12.15&&max(stripe.x,stripe.y)>12.)albedo=vec3(.96,.8,.42);
        if(abs(length(stripe)-5.2)<.06)albedo=vec3(.92,.93,.76);
        if(max(stripe.x,stripe.y)<3.6 && grid(world.xz*1.25,.9)>.5)albedo*=.88;
    }
    if (surface>1.5 && surface<2.5) {
        vec2 p=vec2(world.x+world.z,world.y);
        albedo*=1.-.15*grid(p*.75,1.);
        albedo*=.975+.05*rand2(floor(p*.75));
    }
    vec3 proj=(light*vec4(world+n*.02,1.)).xyz*.5+.5;
    float s=0.;
    if(all(lessThan(abs(proj.xy-.5),vec2(.499)))) {
       for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)
           s+=step(texture(shadow,proj.xy+vec2(i,j)/3072.).r,proj.z-.00035)/9.;
    }
    vec3 shade=vec3(.585,.678,.762)+n.y*.115+vec3(.56,.494,.374)*key*(1.-s);
    vec3 color=shade*albedo;
    if(surface>2.5)color=albedo*1.12;
    color=mix(color,vec3(.76,.857,.89),1.-exp(-.000092*dist*dist));
#ifdef LABELS
    bool barrier=distance(col,vec3(212,83,49)/255.)<.01 || distance(col,vec3(240,238,229)/255.)<.01;
    bool rails=distance(col,vec3(229,166,75)/255.)<.01;
    outc=vec4(float(barrier),float(rails),0.,1.)+vec4(color*0.00001,0.);
#else
    outc=vec4(color,1.);
#endif
}
'''.replace('#version 330', '#version 330'+('\n#define DETAILED 1' if detailed else '')+
            ('\n#define LABELS 1' if labels else '')))
        self.sky=c.program(vertex_shader=r'''#version 330
out vec2 uv;
void main(){uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.;gl_Position=vec4(uv,1.,1.);}
''',fragment_shader=r'''#version 330
in vec2 uv;uniform mat3 look;out vec4 result;
float hash(vec2 v){vec3 p=fract(vec3(v.xyx)*.109);p+=dot(p,p.yzx+33.33);return fract((p.x+p.y)*p.z);}
float noise(vec2 v){vec2 i=floor(v);vec2 f=smoothstep(vec2(0.),vec2(1.),fract(v));return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),f.x),f.y);}
void main(){
    vec3 r=normalize(look*vec3(uv,1.));
    vec3 sky=mix(vec3(.96,.896,.75),vec3(.172,.54,.79),pow(max(0.,r.y),.54));
    vec2 m=2.8*r.xz/max(.012,r.y+.06);
    float fog=(noise(m)*.56+noise(m*2.2)*.27+noise(m*4.8)*.17);
    sky=mix(sky,vec3(.98,.96,.91),smoothstep(.52,.73,fog)*.85*smoothstep(.0,.35,r.y));
    float glow=max(0.,dot(r,normalize(vec3(.42,.63,-.4))));
    result=vec4(sky+vec3(.35,.28,.19)*pow(glow,38.),1.);
}
''')
        self.skyMesh=c.vertex_array(self.sky,[])
        self.sunprog=c.program(vertex_shader='''#version 330
in vec3 xyz;uniform mat4 light;
void main(){gl_Position=light*vec4(xyz,1.);}''',fragment_shader='''#version 330
void main(){}''')
        self.verts=[]
        self.make()
        def store():
            buf=c.buffer(np.array(self.verts,dtype='f').tobytes())
            return c.vertex_array(self.prog,[(buf,"3f 3f 3f 1f","xyz","tone","norm","material")]),buf
        self.geometry,static=store()
        self.verts=[]
        self.drone()
        self.flyer,_=store()
        self.shadow=c.depth_texture((3072,3072))
        self.shadow.compare_func=''
        self.shadow.filter=(gl.NEAREST,gl.NEAREST)
        smap=c.framebuffer(depth_attachment=self.shadow)
        light=np.eye(4)
        z=np.array([.4,.85,-.35]);z=z/np.linalg.norm(z)
        x=np.cross(z,[0,1,0]);x/=np.linalg.norm(x)
        y=np.cross(z,x)
        light[:3,:3]=np.stack([x/42,y/42,-z/100])
        self.light=light
        for p in (self.prog,self.sunprog):p['light'].write(light.T.astype('f').tobytes())
        smap.use();smap.clear(depth=1);c.enable(gl.DEPTH_TEST)
        c.vertex_array(self.sunprog,[(static,"3f 28x","xyz")]).render()
        self.hud=self.makehud()
    def quad(self,pts,col,mat=0):
        q=np.array(pts)
        n=np.cross(q[1]-q[0],q[2]-q[0])
        n=n/np.linalg.norm(n)
        for k in [0,1,2,0,2,3]: self.verts.append([*q[k],*rgb(col),*n,mat])
    def box(self,x,y,z,w,h,d,color,mat=0,rot=0):
        p=np.array([[u*w*.5,v*h*.5,k*d*.5] for u in [-1,1] for v in [-1,1] for k in [-1,1]])
        points=(p+np.array([x,y,z]))@R(rot,0,0).T
        for face in [[0,1,3,2],[4,6,7,5],[0,4,5,1],[2,3,7,6],[0,2,6,4],[1,5,7,3]]:
            self.quad(points[face],color,mat)
    def make(self):
        rng=random.Random(303)
        self.box(0,-.5,0,115,1,115,'a7a499',1)
        # Sawtooth skyline and a row of wings around the central atrium.
        for i in range(64):
            a=i*360/64
            h=rng.uniform(6.,31);dist=rng.uniform(36,68)
            self.box(0,h*.5,-dist,6,h,8,rng.choice(['557080','56747e','6d8794','64717b']),0,a)
            for floor in range(2,int(h),3):self.box(0,floor,-dist+4.05,5.6,.7,.24,'91a5a8',0,a)
        for i in range(12):
            a=i*30.
            def b(*args): self.box(*args,rot=a)
            col=['1a7978','e5663d','ba9e76','427489','cc9743','28625e'][i%6]
            side=22.+rng.uniform(-3,2); h=rng.uniform(4,12.5)
            b(0,h*.5,-side-3,10,h,6,'e4decc',2)
            b(0,h+.21,-side-3,10.5,.42,6.4,'253f4c')
            b(0,h+1,-side-4,5.9,1.74,3.,col)
            for y in np.arange(1.7,h-1.,2.65):
                b(0,y,-side+.11,9.6,2.,.20,'233746')
                for j in range(6):
                    b(-3.96+j*1.58,y,-side+.212,1.47,1.76,.05,rng.choice(['4d7682','224959','304453','99b2ae']))
                    b(-3.96+j*1.58,y+.645,-side+.26,1.44,.04,.04,'b3cac4')
                b(0,y-1.05,-side+.38,10.35,.17,.85,'617777')
            b(-4.5,h*.5,-side+.4,1.25,h,.93,col)
            b(4.5,h*.5,-side+.43,.45,h,.7,'eef1df')
            b(0,4.1,-side+1.1,8,1.45,.6,col)
            b(0,3.3,-side+1.1,8.2,.13,.89,'294552')
            b(-2.2,4.09,-side+1.45,2.6,.25,.04,'fff2bc',3)
            for j in range(i%4+1):b(1.13+j*.54,4.05,-side+1.45,.25,.83,.04,'fff7cc',3)
            if i%3!=1:
                b(1.7,1.30,-side+2.5,3.24,2.6,2.5,col,2)
                for j in range(8):b(.4+j*.39,1.35,-side+3.79,.09,2.26,.11,'d9cab0')
                b(1.7,2.51,-side+2.5,3.34,.23,2.75,'2c434d')
            for j in range(3):
                xx=-4.9+j*4.6
                b(xx,2.45,-14.3,.17,4.9,.17,'34525d')
                b(xx,4.9,-14.3,.76,.13,.79,'193342')
                b(xx,4.75,-14.3,.48,.22,.5,'ffea91',3)
            if i%2:
                for j in range(10):b(-3.6+.78*j,.53,-9.1,.08,1.06,.08,'23434c')
                for y in (.43,1.02):b(-.1,y,-9.1,7.16,.08,.08,'e5a64b')
                b(-.1,.15,-9.1,7.74,.30,.78,'829897')
            else:
                b(3.05,.53,-8.9,2.45,1.06,1.8,'c8c7b8',2)
                b(3.05,1.11,-8.9,2.53,.13,1.86,'465b58')
                for j in range(8):
                    b(3.05+rng.uniform(-.9,.9),1.34+rng.random()*.27,-8.9+rng.uniform(-.42,.42),.6,.57,.79,rng.choice(['306c58','8aa854','67a571']))
            if i%4==1:
                for j in range(4):
                    b(-2.9+j*1.2,.41,-6.5,.54,.82,.55,'d45331')
                    b(-2.9+j*1.2,.6,-6.5,.56,.18,.56,'f0eee5')
    def drone(self):
        self.box(0,0,0,1.1,.55,1.,'ce5d31')
        self.box(0,.24,0,1.2,.12,1.2,'ffe8b9')
        self.box(0,-.02,0,1.17,.27,1.1,'263944')
        for i in [-1,1]:
            for j in [-1,1]:
                self.box(i*.67,.15,j*.67,.56,.26,.56,'363e4b')
                self.box(i*.67,.32,j*.67,.47,.07,.47,'9ceab2',3)
    def makehud(self):
        ws=self.W;hs=self.H;k=2*1280/ws
        result=Image.new('RGBA',(2560,1440))
        d=ImageDraw.Draw(result)
        def bar(box,r,c): d.rounded_rectangle([i*2 for i in box],r*2,fill=c)
        def draw(x,y,txt,s,col):d.text((2*x,2*y),txt,font=font(s*2),fill=col,anchor='lm')
        bar([42,38,281,94],12,'#10252feb')
        bar([56,51,64,81],4,'#ffc568')
        draw(79,64,'训练场   /   轻帧',21,'#eff6ff')
        bar([1065,38,1238,94],12,'#132734e9')
        draw(1083,64,'01',23,'#ffcf8b');draw(1130,65,'/     06',21,'#f4fdff')
        bar([42,607,360,672],12,'#0a1c25dd')
        bar([63,634,91,642],1,'#c6fff3');bar([73,624,81,652],1,'#c6fff3')
        bar([111,634,332,644],4,'#588380');bar([111,634,290,644],4,'#57eecb')
        bar([1088,607,1238,672],12,'#0a1c25dd')
        draw(1114,636,'24',27,'#fbffff');draw(1165,638,'/  32',19,'#87bbb8')
        for b in [(640,338,640,351),(640,369,640,382),(618,360,631,360),(649,360,662,360)]:
            d.line([i*2 for i in b],fill='#032932',width=10)
            d.line([i*2 for i in b],fill='#f4ffdb',width=5)
        d.ellipse((1274,714,1286,726),fill='white')
        return result.resize((ws,hs),Image.Resampling.LANCZOS)
    def render(self,mode,t,overlay=True):
        c=self.ctx;self.target.use()
        self.target.clear(0,0,0,1,depth=1.)
        y,p,r,fov,pos=(profile if self.detailed else angles)(mode,t)
        view=R(y,p,r)
        T=np.eye(4);T[:3,:3]=view.T;T[:3,3]=-view.T@np.array(pos)
        P=np.zeros((4,4))
        P[0,0]=1./tan(radians(fov*.5)); P[1,1]=P[0,0]*self.W/self.H
        P[2,2]=-1.001;P[2,3]=-.10;P[3,2]=-1.
        c.disable(gl.DEPTH_TEST)
        self.sky['look'].write((view@np.diag([1/P[0,0],1/P[1,1],-1])).T.astype('f').tobytes())
        self.skyMesh.render(vertices=3)
        c.enable(gl.DEPTH_TEST)
        self.shadow.use()
        self.prog['clipper'].write((P@T).T.astype('f').tobytes())
        self.prog['eye'].value=pos
        self.prog['offset'].value=(0.,0.,0.)
        self.geometry.render()
        if mode in ('flick','walk','pitch') or (self.detailed and mode!='storm'):
            self.prog['offset'].value=(4.1*sin(t*.10),3.+.46*cos(t*.18),-5.6)
            self.flyer.render()
        c.copy_framebuffer(self.fbo,self.target)
        bg=Image.frombytes('RGB',(self.W,self.H),self.fbo.read(components=3,alignment=1)).transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        if overlay and mode!='close':bg.paste(self.hud,(0,0),self.hud)
        return bg

def draw_instruments(im,case,i,w,h):
    d=ImageDraw.Draw(im,'RGBA');k=w/1280.
    x=int((640+84*sin(i*.13))*k);y=int(h*.92)
    d.polygon([(x-97*k,h),(x-76*k,y),(x-47*k,y-30*k),(x+12*k,y-30*k),(x+81*k,h)],'#0e2033')
    d.rounded_rectangle([x-30*k,y-47*k,x+11*k,y+26*k],radius=int(k*6),fill='#284459',outline='#61aec1',width=int(3*k))
    d.ellipse([20*k,26*k,180*k,186*k],fill='#0f1b32d9',outline='#b1e1e5',width=int(2*k))
    d.line([(100*k,104*k),(k*(100+51*sin(i*.2)),k*(104+51*cos(i*.2)))],fill='#fcba81',width=3)
    d.text((w*.91,48*k),str(40-i//3),font=font(round(24*k)),fill='white',stroke_fill='black',stroke_width=2)
    d.ellipse([w//2-5,h//2-5,w//2+5,h//2+5],fill='#b8ff78',outline='#144527')
    if case=='dash' and i in (44,45):
        d.rectangle((0,0,w,h),fill='#ffecbbab')

def create(folder,case,w,h,n,detailed,renderer):
    path=folder/'test-clips'/'inputs'/(case+'.mp4')
    pixels=folder/'reference'/(case+'.rgb')
    with pixels.open('xb') as output:
        def frames():
            for i in range(2*n):
                im=renderer.render(case,i*.5,not detailed)
                if detailed:draw_instruments(im,case,i,w,h)
                output.write(im.tobytes())
                if i%2==0:
                    yield im
        encode(path,frames(),30,crf=16 if detailed else 12,keyint=30)
    assert pixels.stat().st_size==2*n*w*h*3
    print('Prepared',case,flush=True)

def prepare(folder):
    if folder.exists() and any(folder.iterdir()):
        raise SystemExit('Choose a new empty benchmark directory.')
    (folder/'test-clips'/'inputs').mkdir(parents=True)
    (folder/'reference').mkdir()
    for group in (simple_cases,detailed_cases):
        detailed=group is detailed_cases
        renderer=None
        for case,(w,h,n) in group.items():
            if renderer is None or (renderer.W,renderer.H)!=(w,h):
                renderer=Renderer(w,h,detailed)
            create(folder,case,w,h,n,detailed,renderer)

def evaluate(folder,case,w,h,n):
    path=folder/'reference'/(case+'.rgb')
    assert path.stat().st_size==n*2*w*h*3,case
    gt=np.memmap(path,dtype='uint8',mode='r',shape=(n*2,h,w,3))
    directory=folder/'test-clips'/'converted'/case
    video=max(directory.glob('*.mp4'),key=lambda p:p.stat().st_mtime_ns)
    values=[]
    with av.open(str(video)) as c:
        count=0
        for i,f in enumerate(c.decode(video=0)):
            assert f.width==w and f.height==h and abs(f.time-i/60.)<.001
            count+=1
            if i%2==0 or i==2*n-1:continue
            im=f.to_ndarray(format='rgb24')
            e=np.abs(im.astype('int16')-gt[i])
            d=(e[:,:,0]+2*e[:,:,1]+e[:,:,2])*.25
            values.append([float(d.mean()),float((d>35).mean()*100)])
        assert count==n*2 and len(values)==n-1,(case,count,n)
    return values

def grade(folder):
    combined=[]
    print('case          samples    error     over35%')
    with (folder/'scores.csv').open('w',encoding='utf-8',newline='') as out:
        writer=csv.writer(out)
        writer.writerow(['case','index60','mae','over35_percent'])
        for group in (simple_cases,detailed_cases):
            for case,(w,h,n) in group.items():
                values=evaluate(folder,case,w,h,n)
                combined.extend(values)
                for j,row in enumerate(values):
                    writer.writerow([case,j*2+1,*row])
                print(f'{case:10s} {len(values):8d}',*(f'{v:9.3f}' for v in np.mean(values,0)))
    print(f'{"combined":10s} {len(combined):8d}',*(f'{v:9.3f}' for v in np.mean(combined,0)))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory',type=Path,help='empty directory for synthetic inputs and output')
    parser.add_argument('--tests',type=Path,help='QingFrameTests.exe built with build.cmd ... test')
    parser.add_argument('--reuse',action='store_true',help='skip rendering, use an existing benchmark')
    parser.add_argument('--grade',action='store_true',help='score latest results even if --tests is omitted')
    args=parser.parse_args()
    folder=args.directory.resolve()
    if not args.reuse:prepare(folder)
    if args.tests:
        subprocess.run([str(args.tests.resolve(strict=True)),'offline'],cwd=folder,check=True)
    if args.tests or args.grade:grade(folder)

if __name__=='__main__':
    main()
