import csv
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIELDS = ['segment_label','event_marker','seq','device_batch_ms','fifo_drop_total','serial_drop_total',
          'ax_g','ay_g','az_g','gx_dps','gy_dps','gz_dps','event_complete','rebound_candidate','rebound_seq']

class ReplayIntegrationTest(unittest.TestCase):
    def test_trigger_bias_and_gap(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            paths = []
            for gap in (False, True):
                path = tmp / ('gap.csv' if gap else 'complete.csv')
                with path.open('w', newline='', encoding='utf-8') as out:
                    writer=csv.DictWriter(out,fieldnames=FIELDS); writer.writeheader()
                    for i in range(35):
                        seq=i+1+(1 if gap and i>=30 else 0)
                        hit=i in (30,31)
                        writer.writerow(dict(segment_label='candidate_impact',event_marker=int(i==30),
                          seq=seq,device_batch_ms=(i//5)*50,fifo_drop_total=int(gap and i>=30),
                          serial_drop_total=0,ax_g=3.6 if hit else 0,ay_g=0,az_g=0 if hit else 1.8,
                          gx_dps=0,gy_dps=0,gz_dps=200 if hit else 0,event_complete=1))
                paths.append(path)
            out=tmp/'report.json'
            subprocess.run([sys.executable,str(ROOT/'tools/replay_impact_csv.py'),
                *map(str,paths),'--out',str(out)],check=True,capture_output=True,text=True)
            report=json.loads(out.read_text(encoding='utf-8'))
            good, bad=report['recordings']
            self.assertEqual(good['replay_quality'],'no_gap_observed')
            self.assertEqual(good['first_trigger_sequence'],32)
            self.assertEqual(good['trigger_samples'][0]['path'],'pulse_rotation')
            self.assertEqual(bad['replay_quality'],'incomplete')
            self.assertEqual(bad['gap_count'],1)
            self.assertIsNone(bad['first_trigger_sequence'])
            self.assertFalse(report['gyro_bias_was_supplied'])
            subprocess.run([sys.executable,str(ROOT/'tools/replay_impact_csv.py'),str(paths[0]),
                '--gyro-bias','0','0','100','--out',str(out)],check=True,capture_output=True,text=True)
            report=json.loads(out.read_text(encoding='utf-8'))
            self.assertTrue(report['gyro_bias_was_supplied'])
            self.assertIsNone(report['recordings'][0]['first_trigger_sequence'])
            # Folder evaluation must not claim verified labels or silently
            # overwrite a historical report, and must flag identical files.
            import shutil
            impacts=tmp/'impacts'; normals=tmp/'normals'; impacts.mkdir(); normals.mkdir()
            shutil.copy(paths[0],impacts/'event.csv'); shutil.copy(paths[0],normals/'same.csv')
            subprocess.run([sys.executable,str(ROOT/'tools/evaluate_impact_samples.py'),
                '--impact-dir',str(impacts),'--normal-dir',str(normals),'--out',str(out)],
                check=True,capture_output=True,text=True)
            summary=json.loads(out.read_text(encoding='utf-8'))
            self.assertEqual(len(summary['duplicate_file_hashes']),1)
            self.assertEqual(len(summary['recordings']),2)
            self.assertIn('not verified',summary['limitations'][0])

if __name__ == '__main__': unittest.main()
