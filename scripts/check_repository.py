"""Small cross-platform repository checks, independent of Qt/MySQL/UI."""
import re
from pathlib import Path
from urllib.parse import unquote
root=Path(__file__).resolve().parent.parent
required=['README.md','CONTRIBUTING.md','SECURITY.md','.gitignore','LibrarySystem.pro','scripts/source_encoding.pri','scripts/prepare_sources.py','docs/SOURCE_ENCODING.md','docs/GITHUB_UPLOAD.md']
for name in required:
    assert (root/name).is_file(), 'Missing file: '+name
text=(root/'README.md').read_text(encoding='utf-8')
checked=0
for target in re.findall(r'!?\[[^\]]*\]\(([^)]+)\)',text):
    if target.startswith(('https://','http://','#')):continue
    path=unquote(target.split('#',1)[0])
    assert (root/path).exists(), 'Broken README link: '+target
    checked+=1
for path in [root/'README.md',root/'CONTRIBUTING.md',root/'SECURITY.md',*root.glob('.github/**/*.yml'),*root.glob('.github/**/*.md')]:
    raw=path.read_bytes();decoded=raw.decode('utf-8',errors='strict')
    assert '\ufffd' not in decoded and decoded.encode('utf-8')==raw,path
print('Repository files and UTF-8 metadata OK; README local links:',checked)
print('This check does not compile Qt or execute database/UI tests.')
