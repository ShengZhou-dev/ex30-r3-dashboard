"""GX784 R3 two-part enclosure, mm.  Local, offline generation after installing
Python 3.12, numpy, trimesh and cadquery-ocp-novtk. Run python3 r3_case.py.
Assembled coordinates seen from the front: right = +X, top = +Y, rear face = Z0.
STEP files stay in common assembly coordinates. STL / 3MF parts face the bed.
"""
from pathlib import Path
import math, zipfile, xml.etree.ElementTree as ET, tempfile
import numpy as np
import trimesh
from OCP.gp import gp_Pnt, gp_Vec
from OCP.GC import GC_MakeArcOfCircle
from OCP.BRepBuilderAPI import (BRepBuilderAPI_MakeEdge, BRepBuilderAPI_MakeWire,
                                BRepBuilderAPI_MakeFace)
from OCP.BRepPrimAPI import BRepPrimAPI_MakeBox, BRepPrimAPI_MakePrism
from OCP.BRepOffsetAPI import BRepOffsetAPI_ThruSections
from OCP.BRepAlgoAPI import BRepAlgoAPI_Cut, BRepAlgoAPI_Fuse, BRepAlgoAPI_Common
from OCP.ShapeUpgrade import ShapeUpgrade_UnifySameDomain
from OCP.TopExp import TopExp_Explorer
from OCP.TopAbs import TopAbs_SOLID
from OCP.BRepCheck import BRepCheck_Analyzer
from OCP.BRepMesh import BRepMesh_IncrementalMesh
from OCP.StlAPI import StlAPI_Writer
from OCP.STEPControl import STEPControl_Writer, STEPControl_AsIs
from OCP.IFSelect import IFSelect_RetDone
from OCP.GProp import GProp_GProps
from OCP.BRepGProp import BRepGProp

ROOT = Path(__file__).resolve().parent.parent
CAD = ROOT/'CAD'
STL = ROOT/'STL'
# Panel and seat. In this orientation the display FPC folds around the LEFT edge.
L, H, PANEL_T = 206.18, 67.80, 4.60
HALF_X, HALF_Y = L/2, H/2
GLASS_GAP = .36           # clearance on each side of the front locator
TRAY_GAP = .61
WALL, SLIP, SKIRT = 2.10, .30, 1.60
FLOOR, DEPTH, FACE = 2.40, 15.60, 2.00
SEAT_GAP = .40             # extra thickness beyond bare panel
FRONT = FLOOR + DEPTH
TOP = FRONT + FACE
LEDGE = FRONT - PANEL_T - SEAT_GAP
SEAM = FLOOR + .8
RIM = FRONT - 2.40
IX, IY = HALF_X + TRAY_GAP, HALF_Y + TRAY_GAP
TX, TY = IX + WALL, IY + WALL
CX, CY = TX + SLIP, TY + SLIP
X, Y = CX + SKIRT, CY + SKIRT
RAD = 4.8
# AA 190.08 x 59.40, with right/bottom insets 7.80 and 3.80.
AA_X, AA_Y = HALF_X-7.80-190.08/2, -HALF_Y+3.80+59.40/2
WINDOW_R = .35
WINDOW = (191.50, 60.60, AA_X-.02, AA_Y+.05)  # width,height,centre
# Opening endpoints measured inward from the panel's RIGHT end, not from case edge.
USB_NEAR, USB_FAR = 28., 78.
U0, U1 = HALF_X-USB_FAR, HALF_X-USB_NEAR
USB_TOP = FRONT - 4.40
# Hook abscissae on each long edge. No visible cuts on top or back.
HOOKS = {1: (-78., -26., 26., 78.), -1: (-78., -26., 10., 86.)}
REACH = .90               # bead height; net engagement = REACH - SLIP
BAR = 10.
TEST_START = 3.0
FLEX = (-24., 23.)        # relief for folded FPC at left end

def edge(a,b):
    return BRepBuilderAPI_MakeEdge(gp_Pnt(*a),gp_Pnt(*b)).Edge()
def arc(a,b,c):
    c3 = GC_MakeArcOfCircle(gp_Pnt(*a),gp_Pnt(*b),gp_Pnt(*c)).Value()
    return BRepBuilderAPI_MakeEdge(c3).Edge()
def wire(edges):
    m=BRepBuilderAPI_MakeWire()
    for e in edges: m.Add(e)
    assert m.IsDone()
    return m.Wire()
def rr(x,y,r,z,dx=0.,dy=0.):
    """A rounded rectangle specified by half-width and half-height."""
    assert 0<r<min(x,y)
    k=r/math.sqrt(2)
    p=lambda u,v:(u+dx,v+dy,z)
    a,b,c,d,e,f,g,h = (p(x-r,-y),p(x,-y+r),p(x,y-r),p(x-r,y),
                        p(-x+r,y),p(-x,y-r),p(-x,-y+r),p(-x+r,-y))
    return wire([arc(a,p(x-r+k,-y+r-k),b),edge(b,c),arc(c,p(x-r+k,y-r+k),d),
                 edge(d,e),arc(e,p(-x+r-k,y-r+k),f),edge(f,g),
                 arc(g,p(-x+r-k,-y+r-k),h),edge(h,a)])
def prism(w,vector):
    return BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(w).Face(),gp_Vec(*vector)).Shape()
def poly(pts,vector):
    return prism(wire([edge(a,b) for a,b in zip(pts,pts[1:]+pts[:1])]),vector)
def loft(*profiles):
    op=BRepOffsetAPI_ThruSections(True,True,1e-7)
    op.CheckCompatibility(False)
    for profile in profiles: op.AddWire(rr(*profile))
    op.Build()
    assert op.IsDone()
    return op.Shape()
def box(x0,x1,y0,y1,z0,z1):
    return BRepPrimAPI_MakeBox(gp_Pnt(x0,y0,z0),gp_Pnt(x1,y1,z1)).Shape()
def bo(a,b,method):
    op=method(a,b)
    assert op.IsDone()
    return op.Shape()
def add(a,b):return bo(a,b,BRepAlgoAPI_Fuse)
def cut(a,b):return bo(a,b,BRepAlgoAPI_Cut)
def common(a,b):return bo(a,b,BRepAlgoAPI_Common)
def finish(a):
    op=ShapeUpgrade_UnifySameDomain(a,True,True,False)
    op.Build()
    shape=op.Shape()
    solids=TopExp_Explorer(shape,TopAbs_SOLID)
    assert solids.More()
    solid=solids.Current()
    solids.Next()
    assert not solids.More() and BRepCheck_Analyzer(solid).IsValid()
    return solid
def volume(s):
    props=GProp_GProps()
    BRepGProp.VolumeProperties_s(s,props)
    return props.Mass()
def xbar(x,w,side,points):
    return poly([(x-w/2,side*y,z) for y,z in points],(w,0,0))
def snap(x,side,pocket):
    # Both slopes print in the as-exported orientation. The near-vertical
    # rear skirt flexes outwards. The bead never enters the panel envelope.
    z=SEAM
    if pocket:
        return xbar(x,BAR+1.8,side,[(TY+.4,z+.03),(TY,z+.30),(TY-.95,z+1.25),
                  (TY-.95,z+2.05),(TY,z+2.62),(TY+.4,z+2.86)])
    return xbar(x,BAR,side,[(CY+.18,z+.22),(CY,z+.45),(CY-REACH,z+1.60),
                             (CY-REACH,z+2.06),(CY,z+2.60),(CY+.18,z+2.71)])
def cable_notch():
    # Open at the seam, with rounded corners at the closed end. No long bridge.
    r=1.8
    k=r/math.sqrt(2)
    p=lambda x,z:(x,-Y-1,z)
    a,b,c,d,e,f=p(U0,-2),p(U1,-2),p(U1,USB_TOP-r),p(U1-r,USB_TOP),p(U0+r,USB_TOP),p(U0,USB_TOP-r)
    return prism(wire([edge(a,b),edge(b,c),arc(c,p(U1-r+k,USB_TOP-r+k),d),
                       edge(d,e),arc(e,p(U0+r-k,USB_TOP-r+k),f),edge(f,a)]),(0,9,0))
def front():
    a=loft((X-.20,Y-.20,RAD-.20,SEAM),(X,Y,RAD,SEAM+.20),
           (X,Y,RAD,TOP-1.20),(X-1.20,Y-1.20,RAD-1.20,TOP))
    a=cut(a,loft((CX+.30,CY+.30,3.5,SEAM-.4),(CX+.30,CY+.30,3.5,SEAM),
                 (CX,CY,3.20,SEAM+.35),(CX,CY,3.20,RIM+.20)))
    gx,gy=HALF_X+GLASS_GAP,HALF_Y+GLASS_GAP
    a=cut(a,loft((gx+.50,gy+.50,1.05,RIM-.2),(gx+.50,gy+.50,1.05,RIM+.2),
                 (gx,gy,.55,RIM+.75),(gx,gy,.55,FRONT)))
    # Keep the FPC free even where the locating collar wraps the panel.
    a=cut(a,box(-CX,-IX+1,*FLEX,RIM-.6,FRONT))
    w,h,dx,dy=WINDOW
    def win(d,z):return (w/2+d,h/2+d,WINDOW_R+d,z,dx,dy)
    a=cut(a,loft(win(0,FRONT-.3),win(0,FRONT+.50),win(1.40,TOP),win(1.40,TOP+.4)))
    a=cut(a,cable_notch())
    for side,xs in HOOKS.items():
        for x in xs: a=add(a,snap(x,side,False))
    return finish(a)
def back():
    b=loft((X-.80,Y-.80,RAD-.80,0),(X,Y,RAD,.80),
           (X,Y,RAD,SEAM-.20),(X-.2,Y-.2,RAD-.2,SEAM))
    b=add(b,loft((TX,TY,2.90,FLOOR),(TX,TY,2.90,RIM-.8),
                 (TX-.70,TY-.70,2.20,RIM)))
    b=cut(b,prism(rr(IX,IY,.80,FLOOR),(0,0,TOP)))
    b=cut(b,box(-X-1,-IX+1,*FLEX,FLOOR+4.20,TOP))
    # The wall must stay open above the port for straight insertion of the PCB.
    b=cut(b,box(U0-.50,U1+.50,-Y-1,-IY+1,FLOOR,TOP))
    # Avoid the whole board and both flex tails. Seats touch the rear of the
    # perimeter only. Positive X is on the PCB side of the assembly.
    for s,ranges in [(1,[(-97,-78),(-64,-45),(-30,-11),(6,24),(33,46),(84,98)]),
                     (-1,[(-97,-78),(-64,-45),(-30,-11)])]:
        for x0,x1 in ranges:
            d=3.80
            b=add(b,xbar((x0+x1)/2,x1-x0,s,[(IY+.28,FLOOR-.1),(IY-d+.60,FLOOR-.1),
                       (IY-d+.60,LEDGE-1.4),(IY-d,LEDGE-.65),(IY-d,LEDGE),(IY+.28,LEDGE)]))
    # Tiny chamfered ledges at the right metal edge; the PCB area below stays clear.
    for y0,y1 in [(-29.,-19.),(2.,12.)]:
        b=add(b,poly([(x,y0,z) for x,z in [(IX+.25,LEDGE-2.2),(IX,LEDGE-2.2),
                     (IX-1.65,LEDGE-.45),(IX-1.65,LEDGE),(IX+.25,LEDGE)]],(0,y1-y0,0)))
    for side,xs in HOOKS.items():
        for x in xs:b=cut(b,snap(x,side,True))
    for x in [-78.,86.]:
        b=cut(b,box(x-5,x+5,-Y-.5,-TY-.05,FLOOR,SEAM+.04))
    return finish(b)
def test_parts(a,b):
    tail=box(TEST_START,X+2,-Y-1,Y+1,-.5,TOP+1)
    ta=finish(common(a,tail))
    tb=common(b,tail)
    # Three openings save filament while retaining a crossbar for depth checks.
    for start,end in [(TEST_START-1,42.),(50.,79.),(86.,99.)]:
        tb=cut(tb,box(start,end,-30.,30.,-1,FLOOR+.10))
    return ta,finish(tb)
def as_mesh(s):
    tet=BRepMesh_IncrementalMesh(s,.012,False,.09,False)
    assert tet.IsDone()
    with tempfile.TemporaryDirectory() as d:
        out=Path(d)/'t.stl'
        writer=StlAPI_Writer()
        writer.ASCIIMode=False
        assert writer.Write(s,str(out))
        m=trimesh.load_mesh(str(out))
    assert m.is_volume and m.is_watertight and m.is_winding_consistent
    assert abs(m.volume-volume(s))<1.0
    return m
def export_3mf(parts,path):
    # Independent build items in native millimetres, no machine or filament lock.
    model=ET.Element('model',{'xmlns':'http://schemas.microsoft.com/3dmanufacturing/core/2015/02',
                             'unit':'millimeter','xml:lang':'en-US'})
    ET.SubElement(model,'metadata',name='Title').text=path.stem
    res=ET.SubElement(model,'resources')
    build=ET.SubElement(model,'build')
    for i,(name,m) in enumerate(parts,1):
        obj=ET.SubElement(res,'object',id=str(i),type='model',name=name)
        mesh=ET.SubElement(obj,'mesh')
        vs=ET.SubElement(mesh,'vertices')
        for a,b,c in m.vertices:
            ET.SubElement(vs,'vertex',x=f'{a:.6f}',y=f'{b:.6f}',z=f'{c:.6f}')
        tris=ET.SubElement(mesh,'triangles')
        for a,b,c in m.faces:ET.SubElement(tris,'triangle',v1=str(a),v2=str(b),v3=str(c))
        ET.SubElement(build,'item',objectid=str(i),transform=f'1 0 0 0 1 0 0 0 1 128 {128+(2*i-3)*(Y+5)} 0')
    with zipfile.ZipFile(path,'w',compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml','''<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>''')
        z.writestr('_rels/.rels','''<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="r1" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel" Target="/3D/3dmodel.model"/></Relationships>''')
        z.writestr('3D/3dmodel.model',ET.tostring(model,encoding='utf-8',xml_declaration=True))
def make():
    CAD.mkdir(exist_ok=True,parents=True)
    STL.mkdir(exist_ok=True)
    print('Case: ',X*2,Y*2,TOP, 'Window: ',WINDOW)
    a,b=front(),back()
    test=test_parts(a,b)
    for group,shapes in [('R3-Full',(a,b)),('R3-FitCheck',test)]:
        assert abs(volume(common(*shapes)))<1e-6
        parts=[]
        for i,(sh,n) in enumerate(zip(shapes,('A-Bezel','B-Tray'))):
            name=group+'-'+n
            if group=='R3-Full':
                w=STEPControl_Writer()
                assert w.Transfer(sh,STEPControl_AsIs)==IFSelect_RetDone
                assert w.Write(str(CAD/(name+'.step')))==IFSelect_RetDone
            m=as_mesh(sh)
            if i==0: m.apply_transform(np.diag([1.,-1.,-1.,1.]))
            m.apply_translation([-m.bounds[:,0].mean(),0,-m.bounds[0,2]])
            print(name,'extents:',m.extents,'volume:',round(m.volume,2),'triangles:',len(m.faces))
            m.export(str(STL/(name+'.stl')))
            parts.append((name,m))
        export_3mf(parts,ROOT/(group+'.3mf'))
if __name__=='__main__':make()
