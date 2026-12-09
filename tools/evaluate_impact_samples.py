#!/usr/bin/env python3
"""Replay two user-supplied folders; labels are not independently verified."""
import argparse
import hashlib
import json
import math
import subprocess
import tempfile
from pathlib import Path
from replay_impact_csv import inspect, ROOT


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--impact-dir', type=Path, required=True)
    p.add_argument('--normal-dir', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--gyro-bias', type=float, nargs=3, metavar=('X','Y','Z'))
    p.add_argument('--compiler', default='c++')
    args = p.parse_args()
    if args.gyro_bias and not all(math.isfinite(x) for x in args.gyro_bias):
        p.error('gyro bias must be finite')
    impact = sorted(args.impact_dir.glob('*.csv'))
    normal = sorted(args.normal_dir.glob('*.csv'))
    if not impact or not normal:
        p.error('both folders must contain at least one CSV')
    with tempfile.TemporaryDirectory() as tmp:
        runner = Path(tmp)/'impact_csv_replay.exe'
        subprocess.run([args.compiler,'-std=c++11','-O2',str(ROOT/'tests/impact_csv_replay.cpp'),'-o',str(runner)],check=True)
        records = [{'supplied_group':group, **inspect(path,runner,args.gyro_bias or (0,0,0))}
                   for group,paths in [('candidate_impact',impact),('non_impact',normal)] for path in paths]
    hashes = [r['sha256'] for r in records]
    result = {
        'rule_sha256': hashlib.sha256((ROOT/'src/impact_candidate.h').read_bytes()).hexdigest(),
        'limitations': ['Folder names are supplied labels, not verified ground truth.',
                        'Gap recordings cannot be exactly replayed; gyro bias is unknown unless supplied.',
                        'Candidate-selected recordings cannot establish sensitivity or false-negative rate.',
                        'No independent validation or performance rate is implied.'],
        'gyro_bias_dps': args.gyro_bias or [0,0,0],
        'gyro_bias_was_supplied': args.gyro_bias is not None,
        'duplicate_file_hashes': sorted({h for h in hashes if hashes.count(h)>1}),
        'recordings': records,
    }
    args.out.write_text(json.dumps(result,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
    print(f'Wrote {len(records)} recordings to {args.out}')

if __name__ == '__main__': main()
