"""Package the model independently of firmware and download-tool releases."""
from pathlib import Path
import argparse
import hashlib
import json
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MODEL = ROOT / 'models/lyo-d42'
OUTPUT = ROOT / '.pio/models'
ARCHIVE = 'Lyo-D42-model-assets-1.0.0.zip'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--wiki', type=Path)
    args = parser.parse_args()
    files = sorted(p for p in MODEL.rglob('*') if p.is_file())
    if not (MODEL / 'preview.png').is_file():
        raise SystemExit('Generate preview.png with test/web_imu.cjs first')
    manifest = {p.relative_to(MODEL).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest() for p in files}
    OUTPUT.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(OUTPUT / ARCHIVE, 'w', zipfile.ZIP_DEFLATED) as archive:
        for p in files:
            entry = zipfile.ZipInfo('lyo_d42_description/' + p.relative_to(MODEL).as_posix(), (2026, 1, 1, 0, 0, 0))
            entry.compress_type = zipfile.ZIP_DEFLATED
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, p.read_bytes())
        archive.writestr(zipfile.ZipInfo('lyo_d42_description/SHA256SUMS.txt', (2026, 1, 1, 0, 0, 0)),
                         ''.join(f'{digest}  {name}\n' for name, digest in manifest.items()))
    downloads = {ARCHIVE: OUTPUT / ARCHIVE, 'lowpoly_lyo-d42.stl': MODEL / 'meshes/lowpoly_lyo-d42.stl',
                 'lyo_d42_visual_m.stl': MODEL / 'meshes/lyo_d42_visual_m.stl',
                 'lyo_d42_visual.dae': MODEL / 'meshes/lyo_d42_visual.dae',
                 'lyo-d42-model-preview.png': MODEL / 'preview.png',
                 'lyo-d42-model-license.txt': MODEL / 'LICENSE-CC-BY-4.0.txt'}
    summary = {'creator': 'Lygion', 'license': 'CC-BY-4.0', 'artifacts': {
        name: {'sha256': hashlib.sha256(p.read_bytes()).hexdigest(), 'bytes': p.stat().st_size}
        for name, p in downloads.items()}}
    (OUTPUT / 'model-manifest.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
    if args.wiki:
        wiki = args.wiki.resolve()
        if not (wiki / 'mkdocs.yml').is_file():
            raise SystemExit('Expected an existing MkDocs wiki checkout')
        for locale, prefix in [('zh', 'docs'), ('en', 'docs/en')]:
            target = wiki / prefix / 'reference/robots/lyo-d42'
            assets = target / 'assets'
            assets.mkdir(parents=True, exist_ok=True)
            for name in ('index.md', 'models.md'):
                shutil.copy2(ROOT / 'docs/lyo-wiki' / locale / name, target / name)
            for name, p in downloads.items():
                shutil.copy2(p, assets / name)
            shutil.copy2(OUTPUT / 'model-manifest.json', assets / 'model-manifest.json')
    print(f'Created {OUTPUT / ARCHIVE}; firmware/download-tool archives unchanged; no deployment.')


if __name__ == '__main__':
    main()
