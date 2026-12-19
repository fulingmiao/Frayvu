"""Pixel-accurate scrolling and drag fixtures for the desktop interpolator."""
from PIL import Image,ImageDraw
from functools import lru_cache
import random
import game


@lru_cache(maxsize=1)
def content():
    img=Image.new('RGB',(3010,2380),'#f6f8fa')
    d=ImageDraw.Draw(img)
    rng=random.Random(43019)
    head=game.font(19)
    small=game.font(14,False)
    for col in range(6):
        for i in range(29):
            x,y=20+505*col,10+82*i
            n=col*29+i+1
            d.rounded_rectangle((x,y,x+482,y+74),12,'white','#dce0e3')
            color=rng.choice(['#358790','#32546f','#755351','#6a62a7','#8f7945'])
            d.rounded_rectangle((x+12,y+13,x+60,y+61),12,color)
            d.text((x+36,y+36),f'{n:02d}',font=small,anchor='mm',fill='white')
            title=rng.choice(['沿湖骑行','星空摄影','经典路线','天气和路面','回程时间','露营与补给'])
            d.text((x+72,y+9),title+'  /  '+str(rng.randrange(105,998)),font=head,fill='#192e46')
            d.text((x+72,y+40),f'{rng.randrange(1,13):02d} 月 {rng.randrange(1,28):02d} 日    已更新  ·  {rng.randrange(2,40)} 条记录',
                   font=small,fill='#455471')
            for j in range(12):
                h=rng.randrange(4,42)
                d.rectangle((x+324+j*12,y+54-h,x+330+j*12,y+54),color)
    return img


class Desktop:
    def __init__(self,w,h,detailed=False):
        self.W=w
        self.H=h

    def render(self,mode,t,overlay=True):
        i=round(t*2)
        w,h=self.W,self.H
        dx=i*26 if mode=='horizontal' else 0
        dy=i*21 if mode=='scroll' else i*32 if mode=='pane' else 0
        image=Image.new('RGB',(w,h),'#1c2636')
        if mode=='board':
            image=content().crop((0,0,w,h))
        elif mode=='pane':
            image.paste(content().crop((0,0,w,h)),(0,0))
            image.paste(content().crop((0,dy,515,dy+h-48)),(w-515,48))
        else:
            image.paste(content().crop((dx,dy,dx+w,dy+h-48)),(0,48))
        d=ImageDraw.Draw(image)
        d.rectangle((0,0,w,47),'#1c2636')
        d.text((18,22),'户外笔记    /    汇总    /    路线',fill='#f1f8ff',font=game.font(17),anchor='lm')
        if mode in ('cards','board'):
            for j in range(3):
                x=25+i*(9+3*j)+31*j
                y=108+145*j
                color=['#166978','#c15c22','#5e57a7'][j]
                d.rounded_rectangle((x,y,x+186,y+85),17,color)
                d.text((x+93,y+41),f'路线  {1+j:02d}',anchor='mm',font=game.font(22),fill='white')
        if mode=='scroll':
            d.rectangle((w-28,48,w,h),'#f0f2f9')
            d.rounded_rectangle((w-19,55+i*4,w-11,172+i*4),4,'#7793a5')
        return image


if __name__=='__main__':
    game.Renderer=Desktop
    game.detailed_cases={}
    game.simple_cases={k:(1024,576,25) for k in ('scroll','horizontal','pane','cards','board','still')}
    game.main()
