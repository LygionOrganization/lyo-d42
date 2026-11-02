"""Check unit conversion, topology, resource paths and packaged attribution."""
from pathlib import Path
import collections
import hashlib
import importlib.util
import json
import math
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MODEL = ROOT / 'models/lyo-d42'
spec = importlib.util.spec_from_file_location('product_model', ROOT / 'tools/build_product_model.py')
converter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(converter)
mesh = json.loads((ROOT / 'web/lyo_d42_model.json').read_text())
metadata = json.loads((MODEL / 'model.json').read_text())
source_bytes, source = converter.read_stl(MODEL / 'meshes/lowpoly_lyo-d42.stl')
_, metric = converter.read_stl(MODEL / 'meshes/lyo_d42_visual_m.stl')
assert metadata['source_sha256'] == hashlib.sha256(source_bytes).hexdigest()
assert mesh['creator'] == metadata['creator'] == 'Lygion'
assert mesh['license'] == metadata['license'] == 'CC-BY-4.0'
assert len(source) == len(metric) == len(mesh['faces']) == 392
assert len(mesh['vertices']) == 198
assert set(f[3] for f in mesh['faces']) == {0, 1, 2}
bounds = metadata['source_bounds_mm']
yc = sum(bounds[1]) / 2
edges = collections.Counter()
volume = 0
for original, converted, face in zip(source, metric, mesh['faces']):
    for (x, y, z), point, index in zip(original, converted, face[:3]):
        expected = [-(y-yc)/1000, x/1000, (z-bounds[2][0])/1000]
        assert all(abs(a-b) < 1e-7 for a, b in zip(point, expected))
        assert all(abs(a-b/1000) < 1e-8 for a, b in zip(point, mesh['vertices'][index]))
    a, b, c = converted
    volume += sum(a[i] * (b[(i+1)%3]*c[(i+2)%3]-b[(i+2)%3]*c[(i+1)%3]) for i in range(3))/6
    for a, b in zip(face[:3], face[1:3]+face[:1]):
        edges[tuple(sorted((a,b)))] += 1
assert volume > 0, 'Coordinate conversion must preserve outward winding'
assert set(edges.values()) == {2}
for a, b, i, j in mesh['edges']:
    assert {a,b} <= set(mesh['faces'][i][:3]) & set(mesh['faces'][j][:3])
for axis, size in enumerate([.1976, .1976, .0865]):
    points = [p[axis] for triangle in metric for p in triangle]
    assert math.isclose(max(points)-min(points), size, abs_tol=1e-7)
urdf = ET.parse(MODEL / 'urdf/lyo_d42.urdf').getroot()
assert not urdf.findall('.//inertial')
for node in urdf.findall('.//mesh'):
    prefix = 'package://lyo_d42_description/'
    assert node.attrib['filename'].startswith(prefix)
    assert (MODEL / node.attrib['filename'][len(prefix):]).is_file()
    assert node.attrib.get('scale', '1 1 1') == '1 1 1'
dae = ET.parse(MODEL / 'meshes/lyo_d42_visual.dae').getroot()
ns = {'c': 'http://www.collada.org/2005/11/COLLADASchema'}
assert dae.find('c:asset/c:unit', ns).attrib['meter'] == '1'
assert dae.find('c:asset/c:up_axis', ns).text == 'Z_UP'
assert sum(int(t.attrib['count']) for t in dae.findall('.//c:triangles', ns)) == 392
for float_array in dae.findall('.//c:float_array', ns):
    assert len(float_array.text.split()) == int(float_array.attrib['count'])
# Geometry generation is deterministic and must not modify the supplied source.
generated = [ROOT / 'web/lyo_d42_model.json', MODEL / 'model.json', MODEL / 'urdf/lyo_d42.urdf',
             MODEL / 'meshes/lyo_d42_visual_m.stl', MODEL / 'meshes/lyo_d42_visual.dae']
before = [p.read_bytes() for p in generated]
subprocess.run([sys.executable, str(ROOT / 'tools/build_product_model.py')], check=True)
assert before == [p.read_bytes() for p in generated]
assert source_bytes == (MODEL / 'meshes/lowpoly_lyo-d42.stl').read_bytes()
archive_path = ROOT / '.pio/models/Lyo-D42-model-assets-1.0.0.zip'
if archive_path.is_file():
    with zipfile.ZipFile(archive_path) as archive:
        prefix = 'lyo_d42_description/'
        for line in archive.read(prefix+'SHA256SUMS.txt').decode().splitlines():
            digest, name = line.split('  ', 1)
            assert hashlib.sha256(archive.read(prefix+name)).hexdigest() == digest
        assert b'**Lygion**' in archive.read(prefix+'ATTRIBUTION.md')
        assert len(archive.read(prefix+'LICENSE-CC-BY-4.0.txt')) > 15000
        assert archive.read(prefix+'meshes/lowpoly_lyo-d42.stl') == source_bytes
print('PASS product model: mm/metre conversion, right-handed winding, manifold mesh, DAE/URDF resources, reproducibility, attribution and ZIP checksums')
