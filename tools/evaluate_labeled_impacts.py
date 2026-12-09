#!/usr/bin/env python3
"""Evaluate independently recorded, manually reviewed impact test CSVs.

One CSV per independent test; event windows are manually assigned sample
sequences, not automatically generated trigger markers. This is an offline
replay at nominal 100 Hz, not proof of performance on real hardware.
"""
import argparse
import collections
import hashlib
import json
import math
import subprocess
import tempfile
from pathlib import Path
from replay_impact_csv import ROOT, inspect

HOLD_SAMPLES = 500  # Five seconds at nominal 100 Hz.


def groups(flags):
    """One warning episode per hold period, including repeated trigger samples."""
    episodes = []
    for item in flags:
        seq = item['seq']
        if not episodes or seq - episodes[-1]['last_seq'] >= HOLD_SAMPLES:
            episodes.append({'first_seq':seq, 'last_seq':seq, 'paths':[item['path']]})
        else:
            episodes[-1]['last_seq'] = seq
            if item['path'] not in episodes[-1]['paths']:
                episodes[-1]['paths'].append(item['path'])
    return episodes


def validate_entry(entry):
    for field in ('file','label','group','reviewed','selection','gyro_bias_dps'):
        if field not in entry: raise ValueError(f'missing {field}')
    if entry['label'] not in ('impact','non_impact'): raise ValueError('invalid label')
    if not isinstance(entry['group'],str) or not entry['group'].strip(): raise ValueError('group must be a nonempty string')
    if type(entry['reviewed']) is not bool: raise ValueError('reviewed must be true or false')
    if entry['selection'] not in ('independent','triggered','unknown'): raise ValueError('invalid selection')
    bias = entry['gyro_bias_dps']
    if not isinstance(bias,list) or len(bias)!=3 or any(type(x) not in (int,float) or not math.isfinite(x) for x in bias):
        raise ValueError('gyro_bias_dps must contain three finite numbers')
    if entry['label']=='impact':
        if type(entry.get('start_seq')) is not int or type(entry.get('end_seq')) is not int or entry['end_seq'] < entry['start_seq']:
            raise ValueError('impact requires integer start_seq <= end_seq')


def assess(entry, record):
    episodes = groups(record['trigger_samples'])
    reasons = []
    if not entry['reviewed']: reasons.append('label_not_reviewed')
    if entry['selection']!='independent': reasons.append('trigger_selected_or_unknown')
    if record['replay_quality']!='no_gap_observed': reasons.append('incomplete_or_gap')
    first,last = record['sequence_first'],record['sequence_last']
    if entry['label']=='impact':
        start,end=entry['start_seq'],entry['end_seq']
        if start < first or end > last: reasons.append('event_window_outside_recording')
        if any(t['seq'] < start and start-t['seq'] < HOLD_SAMPLES for t in record['trigger_samples']):
            reasons.append('warning_active_before_event')
        hits=[t for t in record['trigger_samples'] if start<=t['seq']<=end]
        outcome='detected' if hits else 'not_detected'
        first_trigger=hits[0]['seq'] if hits else None
    else:
        outcome='warning' if episodes else 'no_warning'
        first_trigger=episodes[0]['first_seq'] if episodes else None
    return {'file':record['file'],'sha256':record['sha256'],'label':entry['label'],
            'group':entry['group'],'eligible':not reasons,'exclusions':reasons,
            'outcome':outcome,'first_matching_trigger_seq':first_trigger,
            'warning_episodes':episodes,'samples':record['samples'],
            'gap_count':record['gap_count'],'event_complete':record['event_complete'],
            'gyro_bias_dps':entry['gyro_bias_dps']}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest',type=Path)
    parser.add_argument('--out',type=Path,required=True)
    parser.add_argument('--compiler',default='c++')
    args=parser.parse_args()
    manifest=json.loads(args.manifest.read_text(encoding='utf-8-sig'))
    entries=manifest.get('recordings')
    if not isinstance(entries,list) or not entries: parser.error('manifest.recordings must be a nonempty list')
    for entry in entries: validate_entry(entry)
    with tempfile.TemporaryDirectory() as tmp:
        runner=Path(tmp)/'impact_csv_replay.exe'
        subprocess.run([args.compiler,'-std=c++11','-O2',str(ROOT/'tests/impact_csv_replay.cpp'),'-o',str(runner)],check=True)
        records=[inspect((args.manifest.parent/entry['file']).resolve(),runner,entry['gyro_bias_dps']) for entry in entries]
    counts=collections.Counter(r['sha256'] for r in records)
    assessed=[]
    for entry,record in zip(entries,records):
        result=assess(entry,record)
        if counts[record['sha256']]>1:
            result['eligible']=False; result['exclusions'].append('duplicate_recording')
        assessed.append(result)
    eligible=[r for r in assessed if r['eligible']]
    impacts=[r for r in eligible if r['label']=='impact']
    controls=[r for r in eligible if r['label']=='non_impact']
    report={
      'rule_sha256':hashlib.sha256((ROOT/'src/impact_candidate.h').read_bytes()).hexdigest(),
      'method': 'One reviewed event window per independently selected CSV; nominal 100 Hz offline replay.',
      'limitations':['Labels, time windows, biases and independence are supplied by the user and not verified by this tool.',
                     'CSV timestamps are batch times; sample timing and bias are approximate.',
                     'These are counts for supplied tests only, not established performance or a medical assessment.',
                     'False-negative evaluation needs independently recorded events, including untriggered events.'],
      'summary':{'eligible_impact_tests':len(impacts), 'impact_tests_detected':sum(r['outcome']=='detected' for r in impacts),
                 'impact_tests_not_detected':sum(r['outcome']=='not_detected' for r in impacts),
                 'eligible_non_impact_tests':len(controls), 'non_impact_tests_with_warning':sum(r['outcome']=='warning' for r in controls),
                 'excluded_tests':len(assessed)-len(eligible)},
      'recordings':assessed,
    }
    args.out.write_text(json.dumps(report,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    print(f"Wrote {len(assessed)} test records to {args.out}")

if __name__=='__main__': main()
