"""Anonymous usability task sheet and local feedback summary; no network access."""
import argparse,csv,json,statistics
from pathlib import Path
TASKS=[('T1','使用读者账号登录并找到一本指定分类的可借书'),('T2','查看推荐原因并找到可借的推荐书'),('T3','预约一本无库存的书并查看自己的排队位置'),('T4','从预约助手找到一本替代书'),('T5','使用管理员账号查看采购建议并解释建议原因'),('T6','退出并重新登录，找到自己的借阅记录')]
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('action',choices=['template','summarize']);p.add_argument('file',type=Path);a=p.parse_args()
 if a.action=='template':
  if a.file.exists():p.error('Output already exists; choose a new file')
  a.file.parent.mkdir(parents=True,exist_ok=True)
  with a.file.open('w',encoding='utf-8-sig',newline='') as f:
   w=csv.writer(f);w.writerow(['participant','task','description','success','seconds','difficulty_1_to_5','note'])
   for t,d in TASKS:w.writerow(['P01',t,d,'','','',''])
  print('Created anonymous task sheet:',a.file)
 else:
  rows=list(csv.DictReader(a.file.open(encoding='utf-8-sig')));valid=[]
  for i,r in enumerate(rows,2):
   if not any(r.get(k,'').strip() for k in ['success','seconds','difficulty_1_to_5']):continue
   if r['task'] not in dict(TASKS) or r['success'] not in ['0','1']:p.error(f'Invalid task/success at row {i}')
   try:s=float(r['seconds']);d=int(r['difficulty_1_to_5']);assert 0<=s<86400 and 1<=d<=5
   except (ValueError,AssertionError):p.error(f'Invalid duration/difficulty at row {i}')
   valid.append((r['participant'],r['task'],int(r['success']),s,d))
  if len({(r[0],r[1]) for r in valid})!=len(valid):p.error('Duplicate participant/task records')
  out={'participants':len({r[0] for r in valid}),'completed_records':len(valid),'tasks':{}}
  for task,_ in TASKS:
   v=[r for r in valid if r[1]==task]
   out['tasks'][task]={'n':len(v),'completion_rate':sum(x[2] for x in v)/len(v) if v else None,'median_seconds':statistics.median(x[3] for x in v) if v else None,'mean_difficulty':statistics.mean(x[4] for x in v) if v else None}
  print(json.dumps(out,ensure_ascii=False,indent=2))
if __name__=='__main__':main()
