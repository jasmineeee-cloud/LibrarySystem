"""Exercise pilot HTTP boundary against the script-owned disposable MySQL only."""
import argparse,json,os,socket,subprocess,sys,time,urllib.request,urllib.error
from pathlib import Path
def main():
 p=argparse.ArgumentParser();p.add_argument('--bridge',required=True);a=p.parse_args()
 if os.environ.get('LIBRARY_TEST_MODE')!='1' or not os.environ.get('LIBRARY_DATABASE','').startswith('library_test_'):p.error('Isolated test environment required')
 with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
 process=subprocess.Popen([sys.executable,str(Path(__file__).with_name('api_server.py')),'--bridge',a.bridge,'--port',str(port)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
 base='http://127.0.0.1:'+str(port)
 def request(data=None,path='/v1/request'):
  req=urllib.request.Request(base+path,data=json.dumps(data).encode() if data is not None else None,headers={'Content-Type':'application/json'})
  with urllib.request.urlopen(req,timeout=30) as r:return json.load(r)
 try:
  for _ in range(50):
   try:request(path='/health');break
   except OSError:time.sleep(.1)
  else:raise RuntimeError('Pilot failed to start')
  assert not request({'action':'catalog'})['success']
  assert not request({'action':'login','username':'admin','password':'wrong'})['success']
  credentials={'username':'admin','password':'Admin@2026'}
  assert request(dict(credentials,action='login'))['role']=='admin'
  table=request(dict(credentials,action='catalog'));assert table['success'] and len(table['rows'])==10
  assert request(dict(credentials,action='unknown'))['error']=='unknown_action'
  print('Pilot API: health, anonymous denial, bad credentials, authenticated role, real catalog and unknown action passed')
 finally:process.terminate();process.wait(timeout=10)
if __name__=='__main__':main()
