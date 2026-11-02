"""Exercise the real flasher backend and CLI without opening any serial port."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools/download_tool'))
from flasher_core import IMAGE_OFFSETS,validate_images,verify_package,flash_arguments


class DownloadToolTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(prefix='lyo-d42-')
        self.addCleanup(self.temp.cleanup)
        self.root=Path(self.temp.name)/'工具 package';(self.root/'bin').mkdir(parents=True)
        image=bytearray(64);image[0]=0xE9;struct.pack_into('<H',image,12,9)
        table=b''.join(struct.pack('<HBBII16sI',0x50AA,*entry,0) for entry in [
            (1,2,0x9000,0x5000,b'nvs'),(1,0,0xE000,0x2000,b'otadata'),
            (0,0x10,0x10000,0x330000,b'app0'),(1,0x82,0x670000,0x180000,b'spiffs')])
        self.images={'bootloader.bin':bytes(image),'partitions.bin':table,
                     'boot_app0.bin':bytes(8192),'firmware.bin':bytes(image)}
        for name,data in self.images.items():(self.root/'bin'/name).write_bytes(data)
        self.manifest=dict(product='Lyo-D42',chip='esp32s3',version='1.0.0',
            images={f'bin/{n}':hex(o) for n,o in IMAGE_OFFSETS.items()},
            files={f'bin/{n}':dict(bytes=len(d),sha256=hashlib.sha256(d).hexdigest()) for n,d in self.images.items()})
        self.write_manifest()

    def write_manifest(self):
        (self.root/'manifest.json').write_text(json.dumps(self.manifest),encoding='utf-8')

    def test_verified_default_preserves_settings(self):
        self.assertEqual(verify_package(self.root)['version'],'1.0.0')
        args=flash_arguments(self.root,'COM9')
        self.assertNotIn('--erase-all',args);self.assertNotIn('--force',args)
        self.assertEqual(args[args.index('--port')+1],'COM9')
        for name,offset in IMAGE_OFFSETS.items():
            self.assertIn(hex(offset),args);self.assertIn(str((self.root/'bin'/name).resolve()),args)
        self.assertIn('--erase-all',flash_arguments(self.root,'COM9',115200,True))

    def test_missing_port_and_invalid_baud_rejected(self):
        for port in (None,'','--help','COM9\n'):
            with self.assertRaises(ValueError):flash_arguments(self.root,port)
        with self.assertRaises(ValueError):flash_arguments(self.root,'COM9',123)

    def test_corrupt_file_rejected(self):
        (self.root/'bin/firmware.bin').write_bytes(b'corrupt')
        with self.assertRaisesRegex(ValueError,'Checksum'):verify_package(self.root)

    def test_traversal_and_offset_rejected(self):
        self.manifest['files']['../outside.bin']={'bytes':0,'sha256':'x'};self.write_manifest()
        with self.assertRaises(ValueError):verify_package(self.root)
        del self.manifest['files']['../outside.bin'];self.manifest['images']['bin/firmware.bin']='0x0';self.write_manifest()
        with self.assertRaisesRegex(ValueError,'offsets'):verify_package(self.root)

    def test_chip_and_partition_bounds(self):
        bad=dict(self.images);bad['firmware.bin']=bad['firmware.bin'][:12]+b'\x00\x00'+bad['firmware.bin'][14:]
        with self.assertRaisesRegex(ValueError,'ESP32-S3'):validate_images(bad)
        bad=dict(self.images);bad['boot_app0.bin']=b'wrong'
        with self.assertRaisesRegex(ValueError,'OTA'):validate_images(bad)
        bad=dict(self.images);bad['firmware.bin']=bad['firmware.bin']+bytes(0x330000)
        with self.assertRaisesRegex(ValueError,'fit'):validate_images(bad)

    def test_cli_verification_only(self):
        report=self.root/'check.json'
        subprocess.run([sys.executable,str(ROOT/'tools/download_tool/lyo_d42_download.py'),
            '--package',str(self.root),'--verify','--report',str(report)],check=True,capture_output=True)
        self.assertEqual(json.loads(report.read_text())['hardware_accessed'],False)


if __name__=='__main__':unittest.main(verbosity=2)
