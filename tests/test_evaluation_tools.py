"""Metric and input-integrity checks; synthetic labels, not user-study results."""
import sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'scripts'))
from evaluate_recommendations import evaluate
class EvaluationTests(unittest.TestCase):
 def setUp(self):
  self.rows=[{'participant':'P01','algorithm':a,'rank':str(i+1),'book':b} for a,books in [('rules',['A','B']),('popular',['B','A'])] for i,b in enumerate(books)]
  self.labels=[{'participant':'P01','book':b,'relevant':str(v)} for b,v in [('A',1),('B',0)]]
 def test_known_ranking(self):
  out=evaluate(self.rows,self.labels,2)
  self.assertEqual(out['matched_users'],1)
  self.assertEqual(out['algorithms']['rules']['precision'],.5)
  self.assertEqual(out['algorithms']['rules']['ndcg'],1)
  self.assertLess(out['algorithms']['popular']['ndcg'],1)
 def test_missing_labels_excluded_from_both_arms(self):
  out=evaluate(self.rows,self.labels[:1],2)
  self.assertEqual(out['matched_users'],0)
  self.assertIsNone(out['algorithms']['rules']['precision'])
 def test_duplicate_labels_rejected(self):
  with self.assertRaises(ValueError):evaluate(self.rows,self.labels*2,2)
 def test_duplicate_ranking_rejected(self):
  with self.assertRaises(ValueError):evaluate(self.rows+[self.rows[0]],self.labels,3)
if __name__=='__main__':unittest.main()
