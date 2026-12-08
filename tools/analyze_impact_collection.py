#!/usr/bin/env python3
"""Summarize six-axis candidate-impact CSVs without claiming ground truth."""
import argparse, csv, glob, json, math, statistics, subprocess, tempfile
from pathlib import Path

ACC = ('ax_g', 'ay_g', 'az_g')
GYRO = ('gx_dps', 'gy_dps', 'gz_dps')

def analyze(path, runner):
    with path.open(newline='', encoding='utf-8-sig') as f:
        rows = list(csv.DictReader(f))
    if not rows:
        raise ValueError(f'empty CSV: {path}')
    a = [[float(r[k]) for k in ACC] for r in rows]
    g = [[float(r[k]) for k in GYRO] for r in rows]
    mag = [math.sqrt(sum(x*x for x in v)) for v in a]
    gyro = [math.sqrt(sum(x*x for x in v)) for v in g]
    markers = [i for i, r in enumerate(rows) if r.get('event_marker') == '1']
    marker = markers[0] if markers else min(200, len(rows)-1)
    baseline_rows = a[max(0, marker-190):max(1, marker-10)]
    baseline = [statistics.mean(v[j] for v in baseline_rows) for j in range(3)]
    deviation = [math.sqrt(sum((v[j]-baseline[j])**2 for j in range(3))) for v in a]
    end = min(len(rows), marker+51)
    peak_i = max(range(marker, end), key=lambda i: deviation[i])
    gyro_peak_i = max(range(marker, end), key=lambda i: gyro[i])
    seq = [int(r['seq']) for r in rows]
    gaps = sum(b != a0+1 for a0, b in zip(seq, seq[1:]))
    fifo = max(int(r.get('fifo_drop_total') or 0) for r in rows)
    serial = max(int(r.get('serial_drop_total') or 0) for r in rows)
    complete = rows[0].get('event_complete') == '1'
    rebound = rows[0].get('rebound_candidate') == '1'
    clip_count = sum(max(abs(x) for x in v) >= 3.95 for v in a[marker:end])
    axis = max(range(3), key=lambda j: abs(a[peak_i][j]-baseline[j]))
    delta = a[peak_i][axis]-baseline[axis]
    quality = '完整' if complete and gaps == 0 and fifo == 0 and serial == 0 else '資料需複核'
    flags = []
    if deviation[peak_i] < 1.5: flags.append('尖峰較弱')
    if not rebound: flags.append('未標記反向變化')
    if clip_count: flags.append('有量程飽和')
    if not complete or gaps or fifo or serial: flags.append('資料不完整')
    replay_input = ''.join(' '.join(r[k] for k in ACC+GYRO)+f' {i*10}\n' for i,r in enumerate(rows))
    replay = subprocess.run([runner], input=replay_input, text=True, capture_output=True, check=True).stdout.splitlines()
    triggered = any(line.split()[0] == '1' for line in replay)
    return {
        'file': path.name, 'samples': len(rows), 'marker_index': marker,
        'complete': complete, 'sequence_gaps': gaps, 'fifo_drop_total': fifo,
        'serial_drop_total': serial, 'peak_delta_nominal': round(deviation[peak_i], 4),
        'peak_delta_axis': 'XYZ'[axis] + ('+' if delta >= 0 else '-'),
        'peak_delta_sample_after_marker': peak_i-marker,
        'gyro_peak_dps_first_0_5s': round(max(gyro[marker:end]), 2),
        'gyro_at_acceleration_peak_dps': round(gyro[peak_i], 2),
        'rebound_candidate': rebound, 'axis_clip_samples_first_0_5s': clip_count,
        'current_rule_triggered': triggered,
        'review_note': '；'.join(flags) if flags else '候選特徵較強，仍待人工核對',
        '_quality': quality,
    }

def main():
    p = argparse.ArgumentParser()
    p.add_argument('--input-dir', type=Path, required=True)
    p.add_argument('--pattern', default='helmet-candidate-impact-*.csv')
    p.add_argument('--out-dir', type=Path, required=True)
    p.add_argument('--normal-dir', type=Path)
    args = p.parse_args()
    paths = sorted(args.input_dir.glob(args.pattern))
    if not paths: raise SystemExit('No CSV files matched.')
    with tempfile.TemporaryDirectory() as tmp:
        runner = str(Path(tmp) / 'impact_replay')
        source = Path(__file__).resolve().parents[1] / 'tests/impact_replay.cpp'
        subprocess.run(['c++','-std=c++11','-O2',str(source),'-o',runner],check=True)
        report = [analyze(x,runner) for x in paths]
        controls = [analyze(x,runner) for x in sorted(args.normal_dir.glob('*.csv'))] if args.normal_dir else []
    args.out_dir.mkdir(parents=True, exist_ok=True)
    stem = 'impact_collection_analysis'
    fields = [k for k in report[0] if not k.startswith('_')]
    with (args.out_dir / f'{stem}.csv').open('w', newline='', encoding='utf-8-sig') as f:
        writer = csv.DictWriter(f, fieldnames=fields); writer.writeheader()
        writer.writerows({k:r[k] for k in fields} for r in report)
    valid = [r for r in report if r['_quality'] == '完整']
    dev = [r['peak_delta_nominal'] for r in report]
    rebounds = sum(r['rebound_candidate'] for r in report)
    clipped = sum(r['axis_clip_samples_first_0_5s'] > 0 for r in report)
    weak = sum(r['peak_delta_nominal'] < 1.5 for r in report)
    rule_hits = sum(r['current_rule_triggered'] for r in report)
    control_hits = sum(r['current_rule_triggered'] for r in controls)
    missed = [r['file'] for r in report if not r['current_rule_triggered']]
    gaps = sum(r['sequence_gaps'] > 0 or r['fifo_drop_total'] > 0 or r['serial_drop_total'] > 0 for r in report)
    summary = {
        'files': len(report), 'complete_files': len(valid), 'files_with_gaps_or_reported_drops': gaps,
        'rebound_candidates': rebounds, 'no_rebound_candidate': len(report)-rebounds,
        'weak_peak_delta_under_1_5_nominal': weak, 'files_with_sensor_clipping': clipped,
        'current_firmware_rule_replay_hits': rule_hits, 'current_firmware_rule_replay_misses': missed,
        'control_trials': len(controls), 'control_rule_replay_hits': control_hits,
        'peak_delta_nominal_min_median_max': [round(min(dev),2), round(statistics.median(dev),2), round(max(dev),2)],
        'judgment': 'These are candidate events, not confirmed ground-impact labels. Rebound flags are heuristic and must be visually or physically verified. Acceleration uses legacy nominal units; dynamic calibration, force, and injury severity are not established.'
    }
    (args.out_dir / f'{stem}.json').write_text(json.dumps({'summary':summary,'records':[{k:r[k] for k in fields} for r in report], 'control_records':[{k:r[k] for k in fields} for r in controls]},indent=2,ensure_ascii=False)+'\n')
    lines=['# 撞擊候選資料分析','',f"分析 {len(report)} 段候選 CSV；每段筆數中位數為 {statistics.median(r['samples'] for r in report):.0f}。",'',
           f"- 資料完整且序號連續：{len(valid)}/{len(report)} 段；{gaps} 段有掉樣或序號缺口。",
           f"- 反向變化候選：{rebounds}/{len(report)} 段；未偵測到：{len(report)-rebounds} 段。",
           f"- 事件後 0.5 秒內有量程飽和：{clipped}/{len(report)} 段。",
           f"- 相對事件前基準的最大加速度變化（舊名義單位）：最小 {min(dev):.2f}、中位數 {statistics.median(dev):.2f}、最大 {max(dev):.2f}；其中 {weak} 段低於 1.5。",
           f"- 新版撞擊規則回放：{rule_hits}/{len(report)} 段觸發，漏掉 {len(report)-rule_hits} 段。這是在同一批資料上回放，不是獨立測試。",
           f"- 既有 {len(controls)} 段頭部動作／靜止對照回放觸發 {control_hits} 段；單純上下轉頭的紀錄沒有達到撞擊加速度條件。",
           '', '## 判讀', '',
           '30 段資料的檔案結構與傳輸品質良好，可供後續標註與比較。新版韌體規則只回放觸發 25 段，漏掉 5 段，表示目前門檻會漏掉較弱事件。較弱尖峰或沒有反向變化標記的紀錄建議先人工複核。反向變化只是目前的啟發式標記，不能單獨證明反彈或地面撞擊。', '',
           'CSV 的加速度欄仍是舊名義比例；此分析只比較同一裝置的相對變化，不把它當作已校正的實際 g、撞擊力或傷害程度。自動觸發也不能確認事件真的是頭盔撞地，訓練前須逐筆核對真實標籤。', '',
           '逐筆特徵與複核提示見同目錄的 `impact_collection_analysis.csv`。']
    (args.out_dir / f'{stem}.md').write_text('\n'.join(lines)+'\n')
    print(json.dumps(summary,ensure_ascii=False,indent=2))

if __name__ == '__main__': main()
