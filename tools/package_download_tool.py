"""Build a portable Windows Lyo-D42 flasher; never open a serial port."""
from pathlib import Path
from datetime import datetime, timezone, timedelta
import hashlib
import json
import shutil
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/download_tool'))
from flasher_core import IMAGE_OFFSETS, validate_images, verify_package

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    release = json.loads((ROOT / 'release.json').read_text(encoding='utf-8'))
    version = release['version']
    build = ROOT / '.pio/build' / release['environment']
    out = ROOT / '.pio/releases' / version
    runtime = ROOT / '.pio/flasher-dist/Lyo-D42-Download-Tool'
    python = ROOT / '.pio/flasher-build/Scripts/python.exe'
    if not python.is_file():
        raise SystemExit('Install tools/download_tool/requirements-build.txt in .pio/flasher-build first.')
    pio=Path.home()/'.platformio/penv/Scripts/pio.exe'
    subprocess.run([str(pio),'run','-e',release['environment']],cwd=ROOT,check=True)
    framework = Path.home() / '.platformio/packages/framework-arduinoespressif32'
    paths = {n: build / n for n in IMAGE_OFFSETS}
    paths['boot_app0.bin'] = framework / 'tools/partitions/boot_app0.bin'
    entries = validate_images({n: p.read_bytes() for n, p in paths.items()})
    subprocess.run([str(python), '-m', 'PyInstaller', '--noconfirm', '--onedir', '--windowed',
        '--name', 'Lyo-D42-Download-Tool', '--distpath', str(ROOT / '.pio/flasher-dist'),
        '--workpath', str(ROOT / '.pio/flasher-work'), '--specpath', str(ROOT / '.pio/flasher-spec'),
        '--paths', str(ROOT / 'tools/download_tool'), '--collect-all', 'esptool',
        str(ROOT / 'tools/download_tool/lyo_d42_download.py')], cwd=ROOT, check=True)
    (runtime / 'bin').mkdir(exist_ok=True)
    for name, path in paths.items():shutil.copy2(path, runtime / 'bin' / name)
    for name in ('README.md', 'README.zh-CN.md', 'Start_Download_Tool.bat', 'Verify_Package.ps1'):
        shutil.copy2(ROOT / 'tools/download_tool' / name, runtime / name)
    for name in ('LICENSE', 'LICENSE-AGPL'):shutil.copy2(ROOT / name, runtime / name)
    subprocess.run([str(python), str(ROOT / 'tools/download_tool/collect_notices.py'), str(runtime / 'licenses/python')], check=True)
    for base, label in ((ROOT / 'lib', 'project-libraries'),
            (ROOT / '.pio/libdeps' / release['environment'], 'firmware-dependencies'), (framework, 'arduino-framework')):
        for p in base.rglob('*'):
            if p.is_file() and any(k in p.name.lower() for k in ('license', 'copying', 'notice', 'copyright')) and p.suffix.lower() in ('', '.txt', '.md', '.rst'):
                target = runtime / 'licenses' / label / p.relative_to(base)
                target.parent.mkdir(parents=True, exist_ok=True);shutil.copy2(p, target)
    files = {p.relative_to(runtime).as_posix(): dict(bytes=p.stat().st_size, sha256=digest(p))
        for p in sorted(runtime.rglob('*')) if p.is_file() and p.name not in ('manifest.json', 'SHA256SUMS.txt')}
    sources = {p.relative_to(ROOT).as_posix(): digest(p) for folder in ('src', 'include', 'lib', 'web')
        for p in sorted((ROOT / folder).rglob('*')) if p.is_file()}
    for p in (ROOT / 'release.json', ROOT / 'platformio.ini', ROOT/'tools/pio_python_path.py', ROOT/'tools/embed_web.py', ROOT/'tools/package_download_tool.py', *sorted((ROOT / 'tools/download_tool').glob('*'))):
        if p.is_file():sources[p.relative_to(ROOT).as_posix()] = digest(p)
    manifest = dict(product='Lyo-D42', version=version, release_status='final', chip='esp32s3', platform='windows-x86_64', flash_size='8MB',
        hardware_validated=release["hardware_validated"], hardware_checks=release.get("hardware_checks",{}), max_speed_mps=release["max_speed_mps"], built_at=datetime.now(timezone(timedelta(hours=8))).isoformat(timespec='seconds'),
        images={f'bin/{n}': hex(o) for n, o in IMAGE_OFFSETS.items()}, partitions=entries, source_files=sources, files=files)
    (runtime / 'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8')
    sums = [f"{v['sha256']}  {n}" for n, v in files.items()]
    sums.append(f"{digest(runtime / 'manifest.json')}  manifest.json")
    (runtime / 'SHA256SUMS.txt').write_text('\n'.join(sums)+'\n', encoding='utf-8')
    verify_package(runtime)
    report = ROOT / '.pio/flasher-self-test.json'
    subprocess.run([str(runtime / 'Lyo-D42-Download-Tool.exe'), '--self-test', '--report', str(report)], check=True, timeout=90)
    result = json.loads(report.read_text(encoding='utf-8'))
    assert result['ok'] and not result['hardware_accessed']
    guard_log=ROOT/'.pio/flasher-port-guard.log'
    guard=subprocess.run([str(runtime/'Lyo-D42-Download-Tool.exe'),'--flash','--port=-invalid','--log',str(guard_log)],timeout=30)
    assert guard.returncode!=0 and 'Select a serial port' in guard_log.read_text(encoding='utf-8')
    out.mkdir(parents=True, exist_ok=True)
    archive = out / f'Lyo-D42-{version}-download-tool-windows.zip'
    with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
        for p in sorted(runtime.rglob('*')):
            if p.is_file():z.write(p, 'Lyo-D42-Download-Tool/'+p.relative_to(runtime).as_posix())
    with zipfile.ZipFile(archive) as z:assert z.testzip() is None
    print(f'Validated portable Windows tool: {archive}')

if __name__ == '__main__':main()
