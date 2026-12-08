#!/usr/bin/env python3
"""Evaluate provisional saturation heuristic against locally labeled trials."""
import argparse,csv,hashlib,json,subprocess,tempfile
from pathlib import Path

def inspect(path,runner):
    with path.open(newline='',encoding='utf-8-sig') as f: rows=list(csv.DictReader(f))
    if not rows: raise ValueError(f'empty file: {path}')
    peaks=[max(abs(float(row[k])) for k in ('ax_g','ay_g','az_g')) for row in rows]
    inputs=''.join(' '.join(row[k] for k in ('ax_g','ay_g','az_g','gx_dps','gy_dps','gz_dps'))+' '+str(i*10)+'\n' for i,row in enumerate(rows))
    lines=subprocess.run([runner],input=inputs,text=True,capture_output=True,check=True).stdout.splitlines()
    candidate=any(line.split()[0]=='1' for line in lines)
    pulse=any(line.split()[1]=='1' for line in lines)
    return {'candidate':candidate,'pulse':pulse,'name':path.name,'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),
            'samples':len(rows),'clip_hits':sum(v>=3.95 for v in peaks),'axis_abs_max_g':max(peaks)}

def main():
    p=argparse.ArgumentParser();p.add_argument('--impact-dir',type=Path,required=True);p.add_argument('--normal-dir',type=Path,required=True);p.add_argument('--out',type=Path,default=Path('training/impact_candidate_evaluation.json'));args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runner=str(Path(tmp)/'impact_replay')
        source=Path(__file__).resolve().parents[1]/'tests/impact_replay.cpp'
        subprocess.run(['c++','-std=c++11','-O2',str(source),'-o',runner],check=True)
        impacts=[inspect(p,runner) for p in sorted(args.impact_dir.glob('helmet-candidate-impact-*.csv'))]
        normals=[inspect(p,runner) for p in sorted(args.normal_dir.glob('*.csv'))]
    if not impacts or not normals: raise ValueError('both positive and negative trials are required')
    result={'method':'acceleration saturation or sharp high-magnitude pulse gated by simultaneous gyro magnitude >= 180 dps','validation':'retrospective tuning on the same examples; no independent test; positive labels confirmed by user; negatives include only stationary and head motions','positive_trials':len(impacts),'positive_trials_triggered':sum(x['candidate'] for x in impacts),'positive_pulse_only':sum(x['pulse'] for x in impacts),'negative_trials':len(normals),'negative_trials_triggered':sum(x['candidate'] for x in normals),'negative_pulse_only':sum(x['pulse'] for x in normals),'impact_trials':impacts,'normal_trials':normals}
    args.out.write_text(json.dumps(result,indent=2)+'\n');print(json.dumps({k:v for k,v in result.items() if not isinstance(v,list)},indent=2))
if __name__=='__main__':main()
