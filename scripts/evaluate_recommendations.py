"""Evaluate matched offline rankings and human labels. Never treat missing labels as negative."""
import argparse,csv,json,math,statistics
from pathlib import Path
def evaluate(rankings,labels,k):
 truth={}
 for r in labels:
  key=(r['participant'],r['book'])
  if key in truth:raise ValueError('Duplicate label')
  value=int(r['relevant'])
  if value not in (0,1):raise ValueError('Labels must be 0 or 1')
  truth[key]=value
 groups={}
 for r in rankings:
  rank=int(r['rank'])
  if rank<1:raise ValueError('Rank must be positive')
  groups.setdefault((r['participant'],r['algorithm']),[]).append((rank,r['book']))
 algorithms=sorted({a for _,a in groups});users=sorted({u for u,_ in groups});metrics={a:[] for a in algorithms};excluded=[]
 for user in users:
  rows={a:sorted(groups.get((user,a),[]))[:k] for a in algorithms}
  for a,items in rows.items():
   if len({x[0] for x in items})!=len(items) or len({x[1] for x in items})!=len(items):raise ValueError('Duplicate rank/book')
  if not algorithms or any(len(rows[a])<k or [x[0] for x in rows[a]]!=list(range(1,k+1)) or any((user,b) not in truth for _,b in rows[a]) for a in algorithms):
   excluded.append(user);continue
  for a,items in rows.items():
   rel=[truth[user,b] for _,b in items];dcg=sum(v/math.log2(i+2) for i,v in enumerate(rel));ideal=sorted([v for (u,_),v in truth.items() if u==user],reverse=True)[:k];idcg=sum(v/math.log2(i+2) for i,v in enumerate(ideal))
   metrics[a].append({'precision':sum(rel)/k,'hit':int(any(rel)),'ndcg':dcg/idcg if idcg else 0})
 return {'k':k,'matched_users':len(users)-len(excluded),'excluded_users':excluded,'algorithms':{a:{'n':len(v),**{key:statistics.mean(x[key] for x in v) if v else None for key in ['precision','hit','ndcg']}} for a,v in metrics.items()},'scope':'Offline relevance labels, not online borrowing conversion or causal improvement'}
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('rankings',type=Path);p.add_argument('labels',type=Path);p.add_argument('--k',type=int,default=5);a=p.parse_args()
 if a.k<1:p.error('k must be positive')
 try:r=evaluate(list(csv.DictReader(a.rankings.open(encoding='utf-8-sig'))),list(csv.DictReader(a.labels.open(encoding='utf-8-sig'))),a.k)
 except (ValueError,KeyError) as e:p.error(str(e))
 print(json.dumps(r,ensure_ascii=False,indent=2))
if __name__=='__main__':main()
