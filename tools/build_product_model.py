"""Derive the embedded visual mesh and metric URDF assets from Lygion's mm STL."""
from pathlib import Path
import collections
import hashlib
import json
import math
import struct
import xml.etree.ElementTree as ET

ROOT=Path(__file__).resolve().parents[1]
MODEL=ROOT/'models/lyo-d42'
PALETTE=[('shell',[174,176,169]),('recess',[30,33,36]),('lamp',[211,219,218])]

def normal(triangle):
    a,b,c=triangle;u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
    n=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]]
    length=math.hypot(*n)
    if length<1e-10:raise ValueError('Degenerate triangle')
    return [x/length for x in n]

def read_stl(path):
    data=path.read_bytes()
    if len(data)<84:raise ValueError('STL header missing')
    count=struct.unpack_from('<I',data,80)[0]
    if count<1 or len(data)!=84+50*count:raise ValueError('Expected a complete binary STL')
    result=[]
    for i in range(count):
        record=struct.unpack_from('<12fH',data,84+50*i)
        vertices=[record[3:6],record[6:9],record[9:12]]
        if not all(math.isfinite(x) for v in vertices for x in v):raise ValueError('Non-finite STL vertex')
        result.append(vertices)
    return data,result

def write_stl(path,triangles):
    header=b'Lygion Lyo-D42 CC-BY-4.0 metres; X forward Y left Z up'.ljust(80,b' ')
    data=bytearray(header+struct.pack('<I',len(triangles)))
    for tri in triangles:data+=struct.pack('<12fH',*normal(tri),*(x for v in tri for x in v),0)
    path.write_bytes(data)

def collada(path,vertices,faces):
    ns='http://www.collada.org/2005/11/COLLADASchema';ET.register_namespace('',ns)
    def add(parent,tag,text=None,**attrs):
        node=ET.SubElement(parent,'{'+ns+'}'+tag,{k:str(v) for k,v in attrs.items()})
        if text is not None:node.text=str(text)
        return node
    root=ET.Element('{'+ns+'}COLLADA',version='1.4.1')
    asset=add(root,'asset');add(add(asset,'contributor'),'author','Lygion')
    add(asset,'unit',name='meter',meter='1');add(asset,'up_axis','Z_UP')
    effects=add(root,'library_effects');materials=add(root,'library_materials')
    for name,rgb in PALETTE:
        effect=add(effects,'effect',id=name+'-effect');profile=add(effect,'profile_COMMON')
        phong=add(add(profile,'technique',sid='common'),'phong')
        add(add(phong,'diffuse'),'color',' '.join(f'{v/255:.6f}' for v in rgb)+' 1')
        add(add(phong,'specular'),'color','0.25 0.25 0.25 1');add(add(phong,'shininess'),'float','24')
        add(add(materials,'material',id=name,name=name),'instance_effect',url='#'+name+'-effect')
    geometry=add(add(root,'library_geometries'),'geometry',id='chassis',name='Lyo-D42')
    mesh=add(geometry,'mesh')
    normals=[normal([vertices[i] for i in f[:3]]) for f in faces]
    for name,values in [('positions',vertices),('normals',normals)]:
        source=add(mesh,'source',id=name)
        add(source,'float_array',' '.join(f'{x:.9g}' for v in values for x in v),id=name+'-array',count=len(values)*3)
        accessor=add(add(source,'technique_common'),'accessor',source='#'+name+'-array',count=len(values),stride=3)
        for axis in 'XYZ':add(accessor,'param',name=axis,type='float')
    add(add(mesh,'vertices',id='vertices'),'input',semantic='POSITION',source='#positions')
    for group,(name,_) in enumerate(PALETTE):
        selected=[(i,f) for i,f in enumerate(faces) if f[3]==group]
        triangles=add(mesh,'triangles',count=len(selected),material=name)
        add(triangles,'input',semantic='VERTEX',source='#vertices',offset=0)
        add(triangles,'input',semantic='NORMAL',source='#normals',offset=1)
        add(triangles,'p',' '.join(f'{index} {i}' for i,f in selected for index in f[:3]))
    scene=add(add(root,'library_visual_scenes'),'visual_scene',id='Scene')
    instance=add(add(scene,'node',id='base_link'),'instance_geometry',url='#chassis')
    binding=add(add(instance,'bind_material'),'technique_common')
    for name,_ in PALETTE:add(binding,'instance_material',symbol=name,target='#'+name)
    add(add(root,'scene'),'instance_visual_scene',url='#Scene')
    ET.indent(root);ET.ElementTree(root).write(path,encoding='utf-8',xml_declaration=True)

def main():
    source=MODEL/'meshes/lowpoly_lyo-d42.stl';data,triangles=read_stl(source)
    points=[p for t in triangles for p in t]
    bounds=[[min(v[i] for v in points),max(v[i] for v in points)] for i in range(3)]
    xc=sum(bounds[0])/2;yc=sum(bounds[1])/2;bottom=bounds[2][0];top=bounds[2][1]
    vertices=[];indices={};faces=[]
    for tri in triangles:
        c=[sum(v[i] for v in tri)/3 for i in range(3)];n=normal(tri)
        material=0
        if (top-.7<c[2]<top-.05) or c[2]<bottom+11:material=1
        if bounds[1][0]+.04<c[1]<bounds[1][0]+.14:
            material=2 if c[0]>23 and c[2]>24 else 1
        face=[]
        for x,y,z in tri:
            # Source front is -Y, identified from the Front reference and front recess.
            p=tuple(round(v,4) for v in (-(y-yc),x-xc,z-bottom))
            if p not in indices:indices[p]=len(vertices);vertices.append(p)
            face.append(indices[p])
        faces.append(face+[material])
    adjacency=collections.defaultdict(list)
    normals=[normal([vertices[i] for i in f[:3]]) for f in faces]
    for i,f in enumerate(faces):
        for a,b in zip(f[:3],f[1:3]+f[:1]):adjacency[tuple(sorted((a,b)))].append(i)
    if any(len(v)!=2 for v in adjacency.values()):raise ValueError('Non-watertight source mesh')
    edges=[]
    for (a,b),pair in adjacency.items():
        i,j=pair
        if sum(x*y for x,y in zip(normals[i],normals[j]))<.985 or faces[i][3]!=faces[j][3]:edges.append([a,b,i,j])
    size=[bounds[1][1]-bounds[1][0],bounds[0][1]-bounds[0][0],top-bottom]
    model=dict(name='Lyo-D42',creator='Lygion',license='CC-BY-4.0',unit='mm',
        vertices=vertices,faces=faces,edges=edges,palette=[v for _,v in PALETTE],size_mm=[round(v,4) for v in size])
    (ROOT/'web/lyo_d42_model.json').write_text(json.dumps(model,separators=(',',':'))+'\n',encoding='utf-8')
    metres=[[v/1000 for v in p] for p in vertices]
    write_stl(MODEL/'meshes/lyo_d42_visual_m.stl',[[metres[i] for i in f[:3]] for f in faces])
    collada(MODEL/'meshes/lyo_d42_visual.dae',metres,faces)
    metadata=dict(product='Lyo-D42',creator='Lygion',license='CC-BY-4.0',license_url='https://creativecommons.org/licenses/by/4.0/',
        source_file=source.name,source_sha256=hashlib.sha256(data).hexdigest(),source_unit='mm',triangles=len(faces),vertices=len(vertices),
        source_bounds_mm=bounds,robot_size_m=[v/1000 for v in size],
        source_to_robot_mm={'x':f'-source_y + {yc:.9f}','y':f'source_x - {xc:.9f}','z':f'source_z - ({bottom:.9f})'},
        frame='right-handed: X forward, Y left, Z up',origin='bounding-box XY centre projected to lowest mesh Z; not a measured wheel-axle/IMU origin',
        modifications=['rigid coordinate transform and millimetre-to-metre conversion','approximate silver/black/lamp materials based on reference photo'],
        limitations=['single rigid visual mesh; no wheel joints','box collision approximation; no mass or inertia supplied','source front inferred as -Y from Front reference; physical alignment unverified'])
    (MODEL/'model.json').write_text(json.dumps(metadata,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    sx,sy,sz=[v/1000 for v in size]
    (MODEL/'urdf/lyo_d42.urdf').write_text(f'''<?xml version="1.0"?>
<!-- Lyo-D42 by Lygion, CC BY 4.0. Visual-only starter; no dynamics invented. -->
<robot name="lyo_d42">
  <link name="base_footprint"/>
  <joint name="footprint_to_base" type="fixed"><parent link="base_footprint"/><child link="base_link"/></joint>
  <link name="base_link">
    <visual><geometry><mesh filename="package://lyo_d42_description/meshes/lyo_d42_visual.dae"/></geometry></visual>
    <!-- Conservative outer box; replace for accurate collision planning. -->
    <collision><origin xyz="0 0 {sz/2:.9f}"/><geometry><box size="{sx:.9f} {sy:.9f} {sz:.9f}"/></geometry></collision>
  </link>
</robot>
''',encoding='utf-8')
    print(f'Built product mesh: {len(vertices)} vertices, {len(faces)} triangles, size mm {model["size_mm"]}')

if __name__=='__main__':main()
