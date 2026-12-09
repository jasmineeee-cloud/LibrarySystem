"""Cross-platform metadata and local-link checks; no Qt/MySQL/UI required."""
import json
import re
from pathlib import Path
from urllib.parse import unquote

ROOT=Path(__file__).resolve().parent.parent
required=['README.md','LICENSE','THIRD_PARTY_NOTICES.md','CONTRIBUTING.md','SECURITY.md','.gitignore','.clang-format','LibrarySystem.pro','scripts/source_encoding.pri','scripts/prepare_sources.py','scripts/toolchain.ps1','scripts/check-environment.ps1','scripts/prepare-release.ps1','docs/SOURCE_ENCODING.md','docs/GITHUB_UPLOAD.md','docs/RELEASING.md','docs/CI.md','docs/code-browser/index.html']
for name in required:
    assert (ROOT/name).is_file(),'Missing file: '+name
documents=[*ROOT.glob('*.md'),*ROOT.glob('docs/**/*.md'),*ROOT.glob('tests/*.md'),*ROOT.glob('.github/**/*.md')]
links=0
for path in documents:
    text=path.read_text(encoding='utf-8')
    for target in re.findall(r'!?\[[^\]]*\]\(([^)]+)\)',text):
        if target.startswith(('https://','http://','#','mailto:')):continue
        relative=unquote(target.split('#',1)[0])
        if not relative:continue
        resolved=(path.parent/relative).resolve()
        assert resolved.is_relative_to(ROOT),'Outside repository: '+str(path)+': '+target
        assert resolved.exists(),'Broken link: '+str(path.relative_to(ROOT))+': '+target
        links+=1
metadata=[*documents,ROOT/'LICENSE',*ROOT.glob('.github/**/*.yml'),*ROOT.glob('scripts/**/*.py'),*ROOT.glob('scripts/**/*.ps1'),*ROOT.glob('docs/**/*.html')]
for path in metadata:
    raw=path.read_bytes();decoded=raw.decode('utf-8',errors='strict')
    assert '\ufffd' not in decoded and decoded.encode('utf-8')==raw,path
version=re.search(r'^VERSION\s*=\s*(\d+\.\d+\.\d+)',(ROOT/'LibrarySystem.pro').read_text('utf-8'),re.M).group(1)
assert 'setApplicationVersion("'+version+'")' in (ROOT/'main.cpp').read_bytes().decode('gbk'),'Application version mismatch'
assert 'v'+version in (ROOT/'README.md').read_text('utf-8'),'README version mismatch'
for path in ROOT.glob('**/*.json'):
    if any(part.startswith(('build','dist','test-runs','.git','work')) for part in path.relative_to(ROOT).parts):continue
    json.loads(path.read_text('utf-8'))
print('Repository metadata OK; checked local links:',links,'; version:',version)
print('This does not compile Qt or execute database/UI tests.')
