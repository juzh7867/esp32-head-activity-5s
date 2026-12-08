#!/usr/bin/env python3
"""Fit six stationary orthogonal accelerometer poses; no writes before validation."""
import argparse,csv,json,hashlib,itertools
from pathlib import Path
import numpy as np

def fit(means, deviations):
    means=np.asarray(means,float);deviations=np.asarray(deviations,float)
    if means.shape!=(6,3) or deviations.shape!=(6,3) or not np.isfinite(means).all() or not np.isfinite(deviations).all():
        raise ValueError('six finite 3-axis samples are required')
    if np.any(deviations>.06):raise ValueError('one or more poses were not sufficiently still')
    if np.any(np.abs(means)>=3.90):raise ValueError('one or more axes may be saturated')
    # Six faces: choose a unique negative and positive pose for each axis.
    best=None
    for perm in itertools.permutations(range(6)):
        spans=np.array([means[perm[2*i+1],i]-means[perm[2*i],i] for i in range(3)])
        if np.all(spans>0) and (best is None or float(spans.sum())>best[0]):best=(float(spans.sum()),perm,spans)
    if best is None:raise ValueError('could not identify six distinct axes')
    _,perm,spans=best
    if np.any(spans<.5) or np.any(spans>5.0):raise ValueError('invalid axis range; include both faces of all axes')
    offset=np.array([(means[perm[2*i+1],i]+means[perm[2*i],i])/2 for i in range(3)])
    scale=2/spans
    corrected=(means-offset)*scale
    for i in range(3):
        for sign,j in [(-1,perm[2*i]),(1,perm[2*i+1])]:
            target=np.eye(3)[i]*sign
            if np.linalg.norm(corrected[j]-target)>.4:raise ValueError('positions not sufficiently aligned to six orthogonal faces')
    return offset,scale,perm,corrected

def read_pose(path):
    meta=json.loads(path.with_suffix('.json').read_text())
    if not meta.get('complete'):raise ValueError(f'incomplete capture: {path}')
    with path.open(newline='') as f:rows=list(csv.DictReader(f))
    a=np.array([[float(row[k]) for k in ('ax_g','ay_g','az_g')] for row in rows])
    if len(a)<300:raise ValueError(f'not enough samples: {path}')
    return np.median(a,axis=0),np.std(a,axis=0),len(a)

def main():
    p=argparse.ArgumentParser();p.add_argument('poses',nargs=6,type=Path);p.add_argument('--output',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    loaded=[read_pose(x) for x in a.poses]; means=np.array([x[0] for x in loaded]); deviations=np.array([x[1] for x in loaded]);offset,scale,order,corrected=fit(means,deviations)
    header='#pragma once\n// Measured six-pose accelerometer calibration; activity classifier only.\n'
    for name,values in [('ACCEL_OFFSET_G',offset),('ACCEL_SCALE',scale)]:header+=f'static const float {name}[3] = '+'{'+', '.join(f'{x:.9f}f' for x in values)+'};\n'
    report={'method':'six-pose axis-aligned min/max fit; raw capture and impact detector remain uncalibrated','offset_g':offset.tolist(),'scale':scale.tolist(),'axis_face_order':list(order),'poses':[{'name':p.name,'sha256':hashlib.sha256(p.read_bytes()).hexdigest(),'median_g':m.tolist(),'std_g':s.tolist(),'corrected_g':c.tolist(),'samples':count} for p,(m,s,count),c in zip(a.poses,loaded,corrected)]}
    a.output.write_text(header);a.report.write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':main()
