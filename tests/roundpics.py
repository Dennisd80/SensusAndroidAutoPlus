"""Pictures of a roundabout as Waze sends them, drawn after a photograph of one in a car (a faint ring, the route on it in full ink, an arrowhead). For core_test.py and emulate.py."""
import io, math
from PIL import Image, ImageDraw
def icon(angle, cw=0, side=256, ink=(255,255,255,255), faint=(255,255,255,90), ground=(0,0,0,0), gap=0, R=.20, width=.11, number=None, head=.17, cy=.56, stem=.40, arm=.0, all_ink=False, shift=(0,0)):
    """a roundabout as Waze draws it: a faint ring, on it the route in full ink from the bottom, and an arrowhead. angle: from the way in, as one drives"""
    S=4; n=side*S
    im=Image.new("RGBA",(n,n),ground); d=ImageDraw.Draw(im)
    c=(n*(.5+shift[0]), n*(cy+shift[1])); r=n*R; wd=n*width
    def at(a, q):   # a from the bottom, as one drives
        s=-1 if cw else 1
        return (c[0]+s*math.sin(math.radians(a))*q, c[1]+math.cos(math.radians(a))*q)
    def road(a0,a1,col):
        for i in range(int((a1-a0)*2)+1):
            x,y=at(a0+i/2,r); d.ellipse((x-wd/2,y-wd/2,x+wd/2,y+wd/2),fill=col)
    if all_ink: road(0,360,ink)
    else: road(0,360,faint)
    if not all_ink:
        if gap: road(-gap if gap else 0,angle+gap,ground)
        road(0,angle,ink)
    def bar(a,q0,q1,col):
        x0,y0=at(a,q0); x1,y1=at(a,q1); d.line((x0,y0,x1,y1),fill=col,width=int(wd))
    bar(0,r,n*stem,ink)
    bar(angle if angle<350 else 345,r,r+n*arm+wd*.3,ink)
    a=angle if angle<350 else 345
    tip=at(a,r+n*arm+n*head); base=at(a,r+n*arm+wd*.2)
    dx,dy=tip[0]-base[0],tip[1]-base[1]; L=math.hypot(dx,dy); px,py=-dy/L*n*head*.75,dx/L*n*head*.75
    d.polygon([tip,(base[0]+px,base[1]+py),(base[0]-px,base[1]-py)],fill=ink)
    if number is not None:
        q=r*.35; x,y=c; d.rectangle((x-q*.4,y-q,x+q*.4,y+q),fill=ink)
    return im.resize((side,side),Image.LANCZOS)
def png(im,**k): b=io.BytesIO(); im.save(b,"PNG",**k); return b.getvalue()
