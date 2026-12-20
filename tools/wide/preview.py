"""Synthetic map fixtures for the R3 host tests."""
import math
import random
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[2]

def example_map(day, native_7b=False):
    # A fictional riverside street grid, designed at twice the output resolution.
    scale = 2
    palette = (['#e3e9e9','#d4dddd','#c2cfd1','#a8cbbb','#badbcc','#a9d4e7','#94bbce',
                '#b4c5cb','#f7faf9','#98acb8','#ffffff','#52697a','#236b8e']
               if day else
               ['#192736','#233346','#2c3e51','#1e3e3b','#234c46','#0d3043','#204354',
                '#354a5c','#455967','#253341','#728491','#a8b9c4','#81b8cb'])
    bg,block,roof,park,grass,water,bank,street,lane,edge,artery,ink,water_label=palette
    im=Image.new('RGB',(640*scale,304*scale),bg)
    d=ImageDraw.Draw(im)
    def coords(pts): return [(round(x*scale),round(y*scale)) for x,y in pts]
    def polygon(points,color): d.polygon(coords(points),fill=color)
    def line(points,color,width): d.line(coords(points),fill=color,width=round(scale*width),joint='curve')
    def xy(u,v): return (u+0.33*v-48, v-0.22*u+42)
    rand=random.Random(21)
    for u in range(-100,800,55):
        for v in range(-160,520,42):
            polygon([xy(u+2,v+2),xy(u+52,v+2),xy(u+52,v+39),xy(u+2,v+39)],block)
            for du in (4,21,38):
                a=v+rand.randint(5,9)
                polygon([xy(u+du,a),xy(u+du+11,a),xy(u+du+11,a+22),xy(u+du,a+22)],roof)
    for u in range(-100,800,55):
        line([xy(u,-170),xy(u,540)],street,2)
    for v in range(-160,520,42):
        line([xy(-120,v),xy(840,v)],lane,2)
    def shore(y): return 455-0.32*y+35*math.sin((y+22)/57)
    ys=range(-12,330,4)
    river=[(shore(y),y) for y in ys]
    polygon([(x-27,y) for x,y in river]+[(x+58,y) for x,y in river[::-1]],park)
    polygon([(x-8,y) for x,y in river]+[(x+49,y) for x,y in river[::-1]],water)
    line([(x-9,y) for x,y in river],bank,2)
    polygon([(35,8),(145,-10),(182,55),(125,81),(69,66)],grass)
    line([(49,9),(76,34),(122,55),(170,44)],park,3)
    roads=[
        [(-10,264),(126,216),(224,180),(304,147),(385,139),(510,168),(658,126)],
        [(31,324),(103,234),(166,166),(237,93),(325,-23)],
        [(297,324),(300,231),(291,168),(256,89),(228,-12)],
        [(574,324),(553,258),(520,171),(496,119),(536,32),(577,-18)],
    ]
    for route in roads: line(route,edge,8); line(route,artery,4)
    def word(x,y,text,color=ink,sz=13):
        font=ImageFont.truetype(str(ROOT/'assets/fonts/Barlow-Medium.ttf'),round(sz*scale*(1.23 if native_7b else 1)))
        d.text((x*scale,y*scale),text,font=font,fill=color,anchor='mm',stroke_width=1,stroke_fill=bg)
    word(103,38,'Riverside Park',ink,14); word(162,257,'West Bank',ink,16)
    word(575,62,'East Bank',ink,16); word(202,130,'Park Avenue'); word(349,118,'River Road')
    word(419,225,'River',water_label,14); word(550,221,'Bridge St')
    if native_7b:
        word(96,283,'ILLUSTRATIVE MAP',ink,11)
        return im.resize((880,416),Image.Resampling.LANCZOS)
    for r,c in [(12,'#578fc2'),(9,'#edf5ff'),(7,'#2875dd')]:
        d.ellipse((scale*(320-r),scale*(152-r),scale*(320+r),scale*(152+r)),fill=c)
    word(93,285,'ILLUSTRATIVE MAP',ink,12)
    return im.resize((640,304),Image.Resampling.LANCZOS)

def rgb565(image):
    rgb=np.asarray(image,dtype=np.uint16)
    return np.ascontiguousarray(((rgb[:,:,0]>>3)<<11)|((rgb[:,:,1]>>2)<<5)|(rgb[:,:,2]>>3))
