"""GBK repository sources -> UTF-8 build-only copies; no global input flags."""
import argparse,os
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--repo',required=True);p.add_argument('--output',required=True);p.add_argument('--file');a=p.parse_args()
root=Path(a.repo).resolve();out=Path(a.output).resolve()
if out.name!='utf8-source' or out.parent==root:raise SystemExit('Use a separate build directory')
files=[root/a.file] if a.file else root.rglob('*')
for source in files:
    if source.resolve().is_relative_to(out):continue
    relative=source.relative_to(root)
    if any(part.startswith(('build','dist','test-runs','.git','work')) for part in relative.parts):continue
    if source.suffix.lower() not in ('.cpp','.c','.h','.hpp'):continue
    raw=source.read_bytes()
    if raw.startswith((b'\xef\xbb\xbf',b'\xff\xfe',b'\xfe\xff')):raise SystemExit('BOM is not allowed: '+str(relative))
    text=raw.decode('gbk',errors='strict')
    if text.encode('gbk')!=raw or '\ufffd' in text:raise SystemExit('Invalid GBK source: '+str(relative))
    target=out/relative;target.parent.mkdir(parents=True,exist_ok=True);data=text.encode('utf-8')
    if not target.exists() or target.read_bytes()!=data:
        temp=target.with_name(target.name+'.'+str(os.getpid())+'.tmp');temp.write_bytes(data);os.replace(temp,target)
    elif a.file:
        # Avoid rerunning the same dependency forever after a comment/timestamp-only edit.
        os.utime(target,None)
