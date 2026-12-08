#!/usr/bin/env python3
"""Record one operator-labelled six-axis trial, preserving data quality flags."""
import argparse
import csv
import datetime
import json
import math
import time
from pathlib import Path
import serial

LABELS = ('still', 'turn_left', 'turn_right', 'head_down', 'head_up', 'accel_pose')
COLUMNS = ('trial_label', 'seq', 'device_batch_ms', 'fifo_drop_total', 'serial_drop_total',
           'ax_g', 'ay_g', 'az_g', 'gx_dps', 'gy_dps', 'gz_dps')

def read_json(port):
    try:
        obj = json.loads(port.readline().decode('utf-8', errors='strict'))
        return obj if isinstance(obj, dict) else {}
    except (ValueError, UnicodeError):
        return {}

def main():
    p=argparse.ArgumentParser()
    p.add_argument('label', choices=LABELS)
    p.add_argument('--port', required=True)
    p.add_argument('--seconds', type=int, default=8, choices=range(3,31))
    p.add_argument('--output', type=Path, default=Path('data/head_gestures'))
    args=p.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime('%Y%m%dT%H%M%S_%fZ')
    path=args.output / (stamp+'_'+args.label+'.csv')
    samples=[]; started=False; stopped=None; sensors=[]
    with serial.Serial(args.port, 230400, timeout=.3) as device:
        device.write(b'API CAPTURE STOP\n')
        deadline=time.monotonic()+4
        while time.monotonic()<deadline:
            o=read_json(device)
            if o.get('type')=='capture_ack' and o.get('enabled') is False: break
        else: raise RuntimeError('沒有收到停止前次串流的確認')
        device.write(b'API CAPTURE START\n')
        deadline=time.monotonic()+5
        while time.monotonic()<deadline:
            o=read_json(device)
            if o.get('type')=='activity_state': sensors.append(o.get('sensor') is True)
            if o.get('type')=='capture_ack' and o.get('enabled') is True: started=True; break
        if not started: raise RuntimeError('沒有收到開始收集的確認')
        print('RECORDING', flush=True)
        deadline=time.monotonic()+args.seconds
        try:
            while time.monotonic()<deadline:
                o=read_json(device)
                if o.get('type')=='activity_state': sensors.append(o.get('sensor') is True)
                v=o.get('v')
                if o.get('type')=='imu_sample' and isinstance(v,list) and len(v)==6 and all(isinstance(x,(float,int)) and math.isfinite(x) for x in v):
                    samples.append([args.label,o.get('seq'),o.get('t'),o.get('fifoDrop'),o.get('serialDrop'),*v])
        finally:
            device.write(b'API CAPTURE STOP\n')
            stop_deadline=time.monotonic()+5
            while time.monotonic()<stop_deadline:
                o=read_json(device)
                if o.get('type')=='capture_ack' and o.get('enabled') is False:
                    stopped=o; break
                v=o.get('v')
                if o.get('type')=='imu_sample' and isinstance(v,list) and len(v)==6 and all(isinstance(x,(float,int)) and math.isfinite(x) for x in v):
                    samples.append([args.label,o.get('seq'),o.get('t'),o.get('fifoDrop'),o.get('serialDrop'),*v])
    with path.open('x',newline='',encoding='utf-8') as f:
        writer=csv.writer(f);writer.writerow(COLUMNS);writer.writerows(samples)
    seq=[r[1] for r in samples]; gaps=sum(max(0,b-a-1) for a,b in zip(seq,seq[1:]) if isinstance(a,int) and isinstance(b,int))
    fifo=[r[3] for r in samples if isinstance(r[3],int)]; sent=[r[4] for r in samples if isinstance(r[4],int)]
    fifo_diff=max(fifo)-min(fifo) if fifo else None
    quality={'trial_label':args.label,'csv':str(path.resolve()),'seconds':args.seconds,'samples':len(samples),'seq_gaps':gaps,'fifo_drop_change':fifo_diff,'serial_drop_total':stopped.get('serialDrop') if stopped else None,'stop_ack':stopped is not None,'sensor_observations':len(sensors),'sensor_failed':any(not x for x in sensors),'sample_label_note':'Trial-level label: movement, return-to-neutral and pauses are mixed; event boundaries need annotation.', 'device_batch_time_note':'Batch read time, not per-sample timestamp; nominal sampling 100 Hz.'}
    quality['complete']=bool(samples and len(samples)>=args.seconds*80 and gaps==0 and fifo_diff==0 and stopped and stopped.get('serialDrop')==0 and sensors and all(sensors))
    path.with_suffix('.json').write_text(json.dumps(quality,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(quality,ensure_ascii=False),flush=True)
    if not quality['complete']: raise SystemExit(2)
if __name__=='__main__': main()
