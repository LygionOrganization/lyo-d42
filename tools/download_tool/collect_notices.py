"""Copy actual installed package notices for a local distribution build."""
import importlib.metadata as metadata
import json
from pathlib import Path
import sys

def main():
    target=Path(sys.argv[1]);target.mkdir(parents=True,exist_ok=True)
    inventory=[]
    for dist in sorted(metadata.distributions(),key=lambda d:d.metadata.get('Name','').lower()):
        name=dist.metadata.get('Name','unknown');copied=[]
        for f in dist.files or []:
            p=Path(str(f));leaf=p.name.lower()
            if any(w in leaf for w in ('license','copying','notice','copyright')) and p.suffix.lower() not in ('.py','.pyc','.pyd'):
                source=Path(dist.locate_file(f))
                if source.is_file():
                    dest=target/name/p.name;dest.parent.mkdir(parents=True,exist_ok=True)
                    if dest.exists() and dest.read_bytes()!=source.read_bytes():dest=dest.with_name(str(len(copied))+'-'+dest.name)
                    dest.write_bytes(source.read_bytes());copied.append(dest.relative_to(target).as_posix())
        inventory.append(dict(name=name,version=dist.version,notices=copied))
    base=Path(sys.base_prefix)/'LICENSE.txt'
    if base.exists():(target/'CPython-LICENSE.txt').write_bytes(base.read_bytes())
    (target/'inventory.json').write_text(json.dumps(inventory,indent=2),encoding='utf-8')

if __name__=='__main__':main()
