#!/usr/bin/env python3
"""Fit a small, interpretable six-axis impact gate using standard Python only."""
import argparse, csv, hashlib, json, math
from pathlib import Path

A=('ax_g','ay_g','az_g'); G=('gx_dps','gy_dps','gz_dps')

def trial(path, positive):
    with path.open(newline='',encoding='utf-8-sig') as f: rows=list(csv.DictReader(f))
    if not rows: raise ValueError(f'empty: {path}')
    mags=[math.sqrt(sum(float(r[k])**2 for k in A)) for r in rows]
    gyro=[math.sqrt(sum(float(r[k])**2 for k in G)) for r in rows]
    if positive:
        markers=[i for i,r in enumerate(rows) if r.get('event_marker')=='1']
        if len(markers)!=1: raise ValueError(f'positive file needs one event marker: {path}')
        start=markers[0]; end=min(len(rows)-1,start+100)
    else:
        start=0;end=len(rows)-1
    pair_peak=max(min(mags[i],mags[i+1]) for i in range(start,end))
    digest=hashlib.sha256(path.read_bytes()).hexdigest()
    return {'path':path,'name':path.name,'positive':positive,'mags':mags,'gyro':gyro,
            'start':start,'end':end,'pair_peak':pair_peak,'sha256':digest}

def predicts(t, threshold, gyro_gate):
    for i in range(t['start'],t['end']):
        if min(t['mags'][i],t['mags'][i+1]) < threshold: continue
        if max(t['gyro'][max(0,i-9):i+2]) >= gyro_gate: return True
    return False

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--positive-dir',type=Path,required=True)
    p.add_argument('--positive-pattern',default='helmet-candidate-impact-*.csv')
    p.add_argument('--negative-dir',type=Path,required=True)
    p.add_argument('--out-header',type=Path,default=Path('src/impact_model.h'))
    p.add_argument('--out-report',type=Path,default=Path('training/impact_model_report.json'))
    p.add_argument('--gyro-gate',type=float,default=150.0)
    a=p.parse_args()
    pos=[trial(x,True) for x in sorted(a.positive_dir.glob(a.positive_pattern))]
    neg=[trial(x,False) for x in sorted(a.negative_dir.glob('*.csv'))]
    if len(pos)<3 or len(neg)<2: raise ValueError('need at least 3 positive and 2 negative trials')
    folds=[];tp=tn=fp=fn=0
    all_trials=pos+neg
    for held in all_trials:
        train_pos=[t['pair_peak'] for t in pos if t is not held]
        train_neg=[t['pair_peak'] for t in neg if t is not held]
        if not train_pos or not train_neg: continue
        threshold=(min(train_pos)+max(train_neg))/2
        pred=predicts(held,threshold,a.gyro_gate)
        actual=held['positive']
        if actual and pred: tp+=1
        elif actual: fn+=1
        elif pred: fp+=1
        else: tn+=1
        folds.append({'held_out':held['name'],'label':'impact' if actual else 'non_impact','threshold':round(threshold,6),'predicted':'impact' if pred else 'non_impact','correct':pred==actual})
    threshold=(min(t['pair_peak'] for t in pos)+max(t['pair_peak'] for t in neg))/2
    threshold=round(threshold,3)
    report={'method':'two consecutive accel-vector magnitudes above a leave-one-trial-out fitted threshold, gated by recent gyro peak',
      'features':'acceleration vector magnitude in legacy nominal units; paired-sample minimum; gyro magnitude max over previous 100 ms and current pair',
      'labels':'positive CSVs are the user-requested ground-impact collection and are assumed positive; negative CSVs are labeled still/head motions',
      'positive_trials':len(pos),'negative_trials':len(neg),'fitted_accel_threshold_nominal':threshold,
      'gyro_gate_dps':a.gyro_gate,'validation':'leave-one-trial-out; folds split whole CSV recordings; no independent users or other shaking activities',
      'cv':{'tp':tp,'fn':fn,'tn':tn,'fp':fp,'sensitivity':tp/(tp+fn),'specificity':tn/(tn+fp)},
      'positive_pair_peak_min_max':[min(t['pair_peak'] for t in pos),max(t['pair_peak'] for t in pos)],
      'negative_pair_peak_min_max':[min(t['pair_peak'] for t in neg),max(t['pair_peak'] for t in neg)],
      'positive_sha256':{t['name']:t['sha256'] for t in pos},'negative_sha256':{t['name']:t['sha256'] for t in neg},'folds':folds,
      'limits':'Small, single-device dataset. Nominal acceleration is not validated dynamic g. This prototype is not a safety or injury detector.'}
    a.out_header.parent.mkdir(parents=True,exist_ok=True);a.out_report.parent.mkdir(parents=True,exist_ok=True)
    a.out_header.write_text('#pragma once\n// Fitted by training/train_impact_threshold.py; see impact_model_report.json.\nconstexpr float IMPACT_TRAINED_MAG_THRESHOLD = %.3ff;\nconstexpr float IMPACT_TRAINED_GYRO_GATE_DPS = %.1ff;\nconstexpr uint8_t IMPACT_TRAINED_CONFIRM_SAMPLES = 2;\n'%(threshold,a.gyro_gate))
    a.out_report.write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('folds','positive_sha256','negative_sha256')},indent=2))
if __name__=='__main__':main()
