#!/usr/bin/env python3
"""Derive directional gyro reference vectors from guided single-direction trials."""
import argparse,csv,hashlib,json,math
from pathlib import Path
import numpy as np

LABELS=('turn_left','turn_right','head_down','head_up')
def load(path):
    info=json.loads(path.with_suffix('.json').read_text())
    if not info.get('complete'): raise ValueError(f'incomplete trial: {path}')
    with path.open(newline='') as f: rows=list(csv.DictReader(f))
    a=np.array([[float(r[k]) for k in ('gx_dps','gy_dps','gz_dps')] for r in rows],dtype=np.float64)
    if len(a)<200 or not np.isfinite(a).all(): raise ValueError(f'invalid samples: {path}')
    return a

def main():
    p=argparse.ArgumentParser();p.add_argument('--still',type=Path,required=True)
    for label in LABELS: p.add_argument('--'+label.replace('_','-'),dest=label,type=Path,required=True)
    p.add_argument('--output',type=Path,default=Path('src/head_motion_reference.h'))
    p.add_argument('--report',type=Path,default=Path('training/head_motion_reference.json'))
    args=p.parse_args();baseline=np.median(load(args.still),axis=0); refs=[]; records={}
    for label in LABELS:
        path=getattr(args,label);values=load(path)-baseline
        speed=np.linalg.norm(values,axis=1);smooth=np.convolve(speed,np.ones(20)/20,mode='same')
        peak=int(np.argmax(smooth));window=values[max(0,peak-20):min(len(values),peak+20)]
        vector=window.mean(axis=0); magnitude=float(np.linalg.norm(vector))
        if magnitude<10: raise ValueError(f'{label}: movement is too weak ({magnitude:.2f} deg/s)')
        refs.append(vector/magnitude)
        records[label]={'file':path.name,'sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'peak_sample':peak,'peak_mean_dps':vector.tolist(),'magnitude_dps':magnitude}
    refs=np.array(refs);dots=refs@refs.T
    if dots[0,1]>-.5 or dots[2,3]>-.5 or np.max(np.abs(dots[:2,2:]))>.8:
        raise ValueError('direction references overlap; guided trials must be repeated')
    literal=', '.join(f'{v:.8f}f' for v in refs.ravel())
    args.output.write_text('#pragma once\n// Personal directional references; see training/head_motion_reference.json.\nstatic const float HEAD_MOTION_REFERENCE[4][3] = {'+','.join('{'+','.join(f'{v:.8f}f' for v in row)+'}' for row in refs)+'};\n')
    report={'method':'Peak 400ms mean gyro after subtracting median stationary gyro; normalized direction; one guided trial per class; unvalidated prototype','classes':records,'still_file':args.still.name,'still_sha256':hashlib.sha256(args.still.read_bytes()).hexdigest(),'gyro_baseline_dps':baseline.tolist(),'pairwise_cosine':dots.tolist(),'mounting':'Valid only for the recorded sensor orientation; turning back is displayed as the opposite direction; no held-pose recognition.'}
    args.report.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':main()
