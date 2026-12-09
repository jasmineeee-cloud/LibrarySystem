"""Loopback-only pilot API. Requests use the same Qt services through a JSON stdin bridge."""
import argparse,json,subprocess
from http.server import BaseHTTPRequestHandler,ThreadingHTTPServer
from pathlib import Path
from threading import BoundedSemaphore
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--bridge',required=True,type=Path);p.add_argument('--port',type=int,default=18765);a=p.parse_args()
 if not a.bridge.is_file():p.error('Build LibraryBridge first')
 bridge=str(a.bridge.resolve());limit=BoundedSemaphore(4)
 class Handler(BaseHTTPRequestHandler):
  def log_message(self,*args):pass
  def send(self,status,data):
   body=json.dumps(data,ensure_ascii=False).encode();self.send_response(status);self.send_header('Content-Type','application/json; charset=utf-8');self.send_header('Content-Length',str(len(body)));self.send_header('Cache-Control','no-store');self.end_headers();self.wfile.write(body)
  def do_GET(self):
   if self.path!='/health':return self.send(404,{'error':'not_found'})
   self.send(200,{'service':'LibrarySystem pilot','scope':'loopback-only'})
  def do_POST(self):
   if self.path!='/v1/request':return self.send(404,{'error':'not_found'})
   try:
    self.connection.settimeout(10)
    if self.headers.get('Transfer-Encoding'):raise ValueError()
    n=int(self.headers.get('Content-Length','0'))
    if not 0<n<=16384:raise ValueError()
    data=json.loads(self.rfile.read(n))
    if not isinstance(data,dict):raise ValueError()
   except (ValueError,TimeoutError):return self.send(400,{'error':'invalid_request'})
   if not limit.acquire(False):return self.send(429,{'error':'busy'})
   try:
    result=subprocess.run([bridge],input=json.dumps(data).encode(),stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=25)
    if result.returncode:return self.send(502,{'error':'bridge_failed'})
    self.send(200,json.loads(result.stdout))
   except subprocess.TimeoutExpired:self.send(504,{'error':'timeout'})
   except (ValueError,OSError):self.send(502,{'error':'bridge_failed'})
   finally:limit.release()
 print('Pilot API: http://127.0.0.1:'+str(a.port)+' (not a production multi-user server)',flush=True)
 ThreadingHTTPServer(('127.0.0.1',a.port),Handler).serve_forever()
if __name__=='__main__':main()
