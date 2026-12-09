"""Validate final delivered GBK bytes and record reproducible source hashes."""
import json,hashlib
from pathlib import Path
root=Path(__file__).resolve().parent.parent
entries=[]
for p in root.rglob('*'):
    relative=p.relative_to(root)
    if p.suffix.lower() not in ('.cpp','.c','.h','.hpp') or any(a.startswith(('build','dist','test-runs','.git','work')) for a in relative.parts):continue
    raw=p.read_bytes()
    if raw.startswith((b'\xef\xbb\xbf',b'\xff\xfe',b'\xfe\xff')):raise ValueError('Unexpected BOM: '+str(relative))
    text=raw.decode('gbk',errors='strict')
    assert text.encode('gbk')==raw and '\ufffd' not in text,relative
    entries.append({'file':relative.as_posix(),'encoding':'GBK / Windows-936','bom':False,'sha256':hashlib.sha256(raw).hexdigest()})
for name,sample in [('src/ui/mainwindow_dashboard.cpp','首页概览'),('src/ui/dashboardwidget.cpp','常用功能'),('src/services/dashboardservice.cpp','超期未还'),('src/ui/navigationgroups.cpp','馆藏管理')]:
    assert sample in (root/name).read_bytes().decode('gbk'),name
report={'encoding':'GBK / Windows-936','bom':False,'files':len(entries),'strict_decode':True,'lossless_round_trip':True,'chinese_samples_verified':True,'entries':entries}
(root/'docs/source-encoding-validation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
print('Verified GBK source files:',len(entries))
