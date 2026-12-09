"""Generate an offline UTF-8 reading page from authoritative GBK sources."""
import argparse
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGE = ROOT/'docs'/'code-browser'/'index.html'
TEMPLATE = '''<!doctype html>
<html lang="zh-CN"><meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>LibrarySystem 源码阅读页</title>
<style>body{margin:0;background:#111927;color:#e5edf7;font:16px "Microsoft YaHei",sans-serif}header{padding:20px;border-bottom:1px solid #334155}h1{font-size:22px}p{line-height:1.7}main{display:grid;grid-template-columns:300px minmax(0,1fr);height:75vh}aside{padding:14px;overflow:auto;border-right:1px solid #334155}button,input{font:inherit;padding:8px;background:#1e293b;color:#e5edf7;border:1px solid #64748b;border-radius:5px}input{width:85%%}aside button{display:block;width:100%%;text-align:left;margin-top:5px;font-size:13px;overflow-wrap:anywhere}section{padding:16px;overflow:auto}pre{font:14px/1.65 Consolas,"Microsoft YaHei",monospace;white-space:pre;tab-size:4}#path{overflow-wrap:anywhere;color:#7dd3fc}small{color:#cbd5e1}@media(max-width:700px){main{grid-template-columns:1fr;height:auto}aside{max-height:220px}section{min-height:500px}}</style>
<header><h1>LibrarySystem 源码阅读页</h1><p>这里以 UTF-8 显示中文，适合阅读和复制。正式源码仍是仓库中的 GBK、无 BOM 文件。<br>复制文本后保存到 Qt Creator 或 Gitee 时，请明确选 GBK（Windows-936）；网页显示正确不代表保存或提交后的编码正确。请勿直接编辑本生成页。</p><small>下方显示原文件的 SHA256，可与正式源码字节核对。更新源码后运行 python scripts/build_code_browser.py。</small></header>
<main><aside><input id="filter" placeholder="搜索文件名" aria-label="搜索文件名"><div id="files"></div></aside><section><div id="path"></div><p><button id="copy">复制当前代码</button> <small id="message"></small></p><small id="hash"></small><pre id="code"></pre></section></main>
<script id="source-data" type="application/json">%s</script>
<script>
const data=JSON.parse(document.getElementById('source-data').textContent);let current=data.find(x=>x.path==='main.cpp')||data[0];
function show(item){current=item;document.getElementById('path').textContent=item.path;document.getElementById('hash').textContent='GBK 原文件 SHA256: '+item.sha256;document.getElementById('code').textContent=item.text;document.getElementById('message').textContent='';}
function list(){const node=document.getElementById('files');node.replaceChildren();for(const item of data.filter(x=>x.path.toLowerCase().includes(document.getElementById('filter').value.toLowerCase()))){const b=document.createElement('button');b.textContent=item.path;b.onclick=()=>show(item);node.appendChild(b);}}
document.getElementById('filter').oninput=list;document.getElementById('copy').onclick=async()=>{try{await navigator.clipboard.writeText(current.text);document.getElementById('message').textContent='已复制，请以 GBK 保存并核对字节。';}catch{document.getElementById('message').textContent='浏览器限制剪贴板，请选中下方代码手动复制。';}};list();show(current);
</script></html>
'''

def render():
    files=[ROOT/'main.cpp', *sorted((ROOT/'src').rglob('*.cpp')), *sorted((ROOT/'src').rglob('*.h')), *sorted((ROOT/'tests').glob('*.cpp')), *sorted((ROOT/'tests').glob('*.h'))]
    data=[]
    for path in files:
        raw=path.read_bytes();text=raw.decode('gbk',errors='strict')
        assert text.encode('gbk')==raw and '\ufffd' not in text
        data.append({'path':path.relative_to(ROOT).as_posix(),'sha256':hashlib.sha256(raw).hexdigest(),'text':text})
    return TEMPLATE % json.dumps(data,ensure_ascii=False,separators=(',',':')).replace('<','\\u003c')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--check',action='store_true');args=p.parse_args()
    expected=render().encode('utf-8')
    if args.check:
        if not PAGE.exists() or PAGE.read_bytes()!=expected:raise SystemExit('Source reading page is stale; run python scripts/build_code_browser.py')
        print('UTF-8 reading page and GBK source hashes match')
    else:
        PAGE.parent.mkdir(parents=True,exist_ok=True);PAGE.write_bytes(expected);print('Generated docs/code-browser/index.html')

if __name__=='__main__':main()
