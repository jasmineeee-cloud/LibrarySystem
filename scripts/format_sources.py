"""Format GBK sources via UTF-8 stdin; verify tokens before replacing originals."""
import argparse
import hashlib
import json
import re
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Strings and comments must be recognized before individual punctuation tokens.
TOKEN = re.compile(r'R"(?P<delimiter>[^ ()\\\t\r\n]{0,16})\(.*?\)(?P=delimiter)"|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*.*?\*/|[A-Za-z_\u0080-\uffff][\w\u0080-\uffff]*|\d+(?:\.\d+)?|[^\s]', re.S)

def tokens(text):
    return [m.group(0) for m in TOKEN.finditer(text)]

def sources():
    return [ROOT/'main.cpp', *sorted((ROOT/'src').rglob('*.cpp')), *sorted((ROOT/'src').rglob('*.h')), *sorted((ROOT/'tests').glob('*.cpp')), *sorted((ROOT/'tests').glob('*.h'))]

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--clang-format', default=shutil.which('clang-format'))
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    if not args.clang_format:
        parser.error('Specify --clang-format with the clang-format executable path.')
    changed = []
    entries = []
    for path in sources():
        raw = path.read_bytes()
        original = raw.decode('gbk', errors='strict')
        if raw.startswith((b'\xef\xbb\xbf', b'\xff\xfe', b'\xfe\xff')) or original.encode('gbk') != raw:
            raise ValueError('Expected GBK without BOM: '+str(path))
        result = subprocess.run([args.clang_format, '--style=file', '--assume-filename='+str(path)], input=original.encode('utf-8'), stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
        formatted = result.stdout.decode('utf-8').replace('\r\n', '\n')
        if tokens(original) != tokens(formatted):
            raise ValueError('Formatter changed source tokens: '+str(path))
        data = formatted.encode('gbk', errors='strict')
        relative = path.relative_to(ROOT).as_posix()
        if raw != data:
            changed.append(relative)
            if not args.check:
                snapshot = ROOT/'work'/'before-format'/relative
                snapshot.parent.mkdir(parents=True, exist_ok=True)
                if not snapshot.exists():
                    snapshot.write_bytes(raw)
                path.write_bytes(data)
        entries.append({'file': relative, 'tokens_unchanged': True, 'sha256': hashlib.sha256(data).hexdigest()})
    if not args.check:
        report = {'files': len(entries), 'changed_files': len(changed), 'encoding': 'GBK / Windows-936, no BOM', 'tokens_unchanged': True, 'entries': entries}
        (ROOT/'docs'/'format-validation.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(('Needs formatting: ' if args.check else 'Formatted: ')+str(len(changed))+' / '+str(len(entries)))
    if args.check and changed:
        raise SystemExit(1)

if __name__ == '__main__':
    main()
