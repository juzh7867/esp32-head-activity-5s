#!/usr/bin/env python3
"""Replay one CSV per recording through the firmware impact rule.

This cannot reconstruct lost samples or exact sensor sample times. Raw gyro bias
must be supplied from the device for a close comparison with firmware. Event
markers and capture labels are user annotations, not verified ground truth.
"""
import argparse
import csv
import hashlib
import json
import math
import subprocess
import tempfile
from pathlib import Path

AXES = ('ax_g', 'ay_g', 'az_g', 'gx_dps', 'gy_dps', 'gz_dps')
ROOT = Path(__file__).resolve().parents[1]


def inspect(path, runner, bias):
    with path.open(encoding='utf-8-sig', newline='') as source:
        rows = list(csv.DictReader(source))
    if not rows:
        raise ValueError(f'{path}: empty CSV')
    required = set(AXES + ('seq', 'fifo_drop_total', 'serial_drop_total'))
    if not required.issubset(rows[0]):
        raise ValueError(f'{path}: missing columns: {sorted(required - rows[0].keys())}')
    if len({r['event_id'] for r in rows if r.get('event_id')}) > 1:
        raise ValueError(f'{path}: expected one event per CSV; split combined files first')
    payload, sequences, gaps, markers, flags, active = [], [], [], [], [], []
    previous = None
    first_seq = None
    previous_counts = None
    for index, row in enumerate(rows):
        try:
            seq = int(row['seq'])
            counts = (int(row['fifo_drop_total']), int(row['serial_drop_total']))
            values = [float(row[k]) for k in AXES]
        except (TypeError, ValueError, KeyError) as exc:
            raise ValueError(f'{path}: invalid row {index+2}: {exc}') from exc
        if not all(math.isfinite(v) for v in values):
            raise ValueError(f'{path}: non-finite sensor value at row {index+2}')
        if first_seq is None: first_seq = seq
        if previous is not None and seq <= previous:
            raise ValueError(f'{path}: non-increasing sequence at row {index+2}')
        if previous_counts is not None and any(a < b for a, b in zip(counts, previous_counts)):
            raise ValueError(f'{path}: drop counter decreased at row {index+2}')
        gap = previous is not None and (seq != previous + 1 or counts != previous_counts)
        if gap: gaps.append({'row': index+2, 'sequence': seq})
        if row.get('event_marker') == '1': markers.append(seq)
        for i in range(3): values[i+3] -= bias[i]
        # Nominal sample clock based on seq; device_batch_ms is not per-sample time.
        virtual_ms = (seq-first_seq) * 10
        payload.append(' '.join(map(str, values)) + f' {virtual_ms} {int(gap)}\n')
        sequences.append(seq)
        previous, previous_counts = seq, counts
    run = subprocess.run([str(runner)], input=''.join(payload), text=True,
                         capture_output=True, check=True)
    lines = run.stdout.splitlines()
    if len(lines) != len(rows):
        raise ValueError(f'{path}: replay returned {len(lines)} of {len(rows)} samples')
    for seq, line in zip(sequences, lines):
        held, why = map(int, line.split())
        if held: active.append(seq)
        if why: flags.append({'seq': seq, 'path': {1:'clip_rotation', 2:'pulse_rotation', 3:'both'}[why]})
    complete_flags = {r.get('event_complete', '') for r in rows}
    complete = None if complete_flags <= {''} else complete_flags == {'1'}
    labels = sorted({r.get('segment_label', '') for r in rows if r.get('segment_label')})
    return {
        'file': str(path), 'sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
        'samples': len(rows), 'sequence_first': sequences[0], 'sequence_last': sequences[-1],
        'segment_labels_unverified': labels, 'marker_sequences_unverified': markers,
        'event_complete': complete, 'gap_count': len(gaps), 'gaps': gaps,
        'initial_drop_counters': {'fifo': int(rows[0]['fifo_drop_total']), 'serial': int(rows[0]['serial_drop_total'])},
        'initial_drop_counters_note': 'Cumulative counters may reflect losses before this recording.',
        'replay_quality': 'incomplete' if gaps or complete is False else 'no_gap_observed',
        'first_trigger_sequence': flags[0]['seq'] if flags else None,
        'trigger_sample_count': len(flags), 'trigger_samples': flags,
        'ever_active': bool(active),
    }


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('csv', nargs='+', type=Path, help='One monitor CSV per independent recording')
    p.add_argument('--gyro-bias', type=float, nargs=3, metavar=('X','Y','Z'),
                   help='Firmware calibration offset in degrees/s; default 0,0,0 (unknown)')
    p.add_argument('--compiler', default='c++')
    p.add_argument('--out', type=Path, required=True)
    args = p.parse_args()
    if args.gyro_bias and not all(math.isfinite(x) for x in args.gyro_bias):
        p.error('gyro bias must be finite')
    with tempfile.TemporaryDirectory() as tmp:
        runner = Path(tmp) / 'impact_csv_replay.exe'
        subprocess.run([args.compiler, '-std=c++11', '-O2', str(ROOT/'tests/impact_csv_replay.cpp'), '-o', str(runner)], check=True)
        records = [inspect(path, runner, args.gyro_bias or (0,0,0)) for path in args.csv]
    result = {
        'rule': 'current src/impact_candidate.h',
        'rule_sha256': hashlib.sha256((ROOT/'src/impact_candidate.h').read_bytes()).hexdigest(),
        'method_limits': ['Nominal 100 Hz timing reconstructed from sequence; batch timestamp is not a sample clock.',
                          'Gyro readings in CSV are uncorrected; firmware subtracts its calibration bias.',
                          'Missing samples are unknown; a gap resets replay history and makes exact replay impossible.',
                          'Markers and labels are unverified; this report does not calculate accuracy, false-positive or false-negative rates.'],
        'gyro_bias_dps': args.gyro_bias or [0,0,0],
        'gyro_bias_was_supplied': args.gyro_bias is not None,
        'recordings': records,
    }
    args.out.write_text(json.dumps(result, indent=2, ensure_ascii=False)+'\n', encoding='utf-8')
    print(f'Wrote {len(records)} recordings to {args.out}')

if __name__ == '__main__':
    main()
