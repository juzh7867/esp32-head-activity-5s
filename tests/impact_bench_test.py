import csv
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
FIELDS=['segment_label','event_marker','seq','device_batch_ms','fifo_drop_total','serial_drop_total',
        'ax_g','ay_g','az_g','gx_dps','gy_dps','gz_dps','event_complete','rebound_candidate','rebound_seq']

def write_trace(path, peak, gap=False, offset=0):
    with path.open('w',newline='',encoding='utf-8') as f:
        w=csv.DictWriter(f,fieldnames=FIELDS); w.writeheader()
        for i in range(50):
            high=peak and i in (30,31)
            w.writerow({'segment_label':'unknown','event_marker':0,'seq':i+1+(1 if gap and i>=30 else 0),
              'device_batch_ms':i//5*50,'fifo_drop_total':int(gap and i>=30),'serial_drop_total':0,
              'ax_g':3.6 if high else offset,'ay_g':0,'az_g':0 if high else 1.8,
              'gx_dps':0,'gy_dps':0,'gz_dps':200 if high else 0,'event_complete':1})

class BenchTest(unittest.TestCase):
    def test_reviewed_independent_and_excluded_cases(self):
        with tempfile.TemporaryDirectory() as folder:
            d=Path(folder)
            write_trace(d/'hit.csv',True)
            write_trace(d/'miss.csv',False,offset=.01)
            write_trace(d/'normal.csv',False,offset=.02)
            write_trace(d/'gap.csv',True,gap=True)
            write_trace(d/'selected.csv',True,offset=.03)
            def entry(name,label,**extra):
                return dict(file=name,label=label,group=name,reviewed=True,selection='independent',gyro_bias_dps=[0,0,0],**extra)
            entries=[entry('hit.csv','impact',start_seq=31,end_seq=40),
                     entry('miss.csv','impact',start_seq=31,end_seq=40),
                     entry('normal.csv','non_impact'),
                     entry('gap.csv','impact',start_seq=31,end_seq=40),
                     {**entry('selected.csv','impact',start_seq=31,end_seq=40),'selection':'triggered'}]
            manifest=d/'manifest.json'; manifest.write_text(json.dumps({'recordings':entries}),encoding='utf-8')
            report=d/'report.json'
            subprocess.run([sys.executable,str(ROOT/'tools/evaluate_labeled_impacts.py'),str(manifest),'--out',str(report)],check=True,capture_output=True,text=True)
            r=json.loads(report.read_text(encoding='utf-8'))
            self.assertEqual(r['summary'],{'eligible_impact_tests':2,'impact_tests_detected':1,
               'impact_tests_not_detected':1,'eligible_non_impact_tests':1,
               'non_impact_tests_with_warning':0,'excluded_tests':2})
            self.assertIn('incomplete_or_gap',r['recordings'][3]['exclusions'])
            self.assertIn('trigger_selected_or_unknown',r['recordings'][4]['exclusions'])
            # Duplicate CSVs cannot silently count as independent tests.
            entries.append(dict(entries[0]));manifest.write_text(json.dumps({'recordings':entries}),encoding='utf-8')
            subprocess.run([sys.executable,str(ROOT/'tools/evaluate_labeled_impacts.py'),str(manifest),'--out',str(report)],check=True,capture_output=True,text=True)
            r=json.loads(report.read_text(encoding='utf-8'))
            self.assertEqual(r['summary']['eligible_impact_tests'],1)
            self.assertIn('duplicate_recording',r['recordings'][0]['exclusions'])

if __name__=='__main__': unittest.main()
