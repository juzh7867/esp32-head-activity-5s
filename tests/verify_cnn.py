#!/usr/bin/env python3
"""Check exported C++ against a NumPy reference on real Auritus rows."""
import re
import subprocess
import sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'training'))
from train_cnn import COLUMNS, forward

root = Path(__file__).resolve().parents[1]
header = (root / 'src/auritus_activity_cnn_weights.h').read_text()
def get(name, shape):
    match = re.search(rf'{name}\[\d+\] = \{{([^}}]+)\}}', header)
    return np.array([float(x.strip().rstrip('f')) for x in match.group(1).split(',')], dtype=np.float32).reshape(shape)
mean, scale = get('CNN_MEAN',(6,)), get('CNN_SCALE',(6,))
p = {k:get(n, shape) for k,n,shape in [('conv_w','CNN_CONV_W',(4,12)),('conv_b','CNN_CONV_B',(12,)),('dense_w','CNN_DENSE_W',(24,4)),('dense_b','CNN_DENSE_B',(4,))]}
X = np.loadtxt(sys.argv[1], delimiter=',', usecols=COLUMNS, dtype=np.float32)[::137][:100]
ref = forward(((X-mean)/scale).reshape(-1,2,3), p)[-1]
runner = '/private/tmp/auritus_cnn_runner'
subprocess.run(['c++','-std=c++11','-O2',str(root/'tests/cnn_runner.cpp'),'-o',runner], check=True)
text=''.join(' '.join(map(str,row))+'\n' for row in X)
out=subprocess.run([runner],input=text,text=True,capture_output=True,check=True)
actual=np.array([[float(n) for n in line.split()] for line in out.stdout.splitlines()])
np.testing.assert_allclose(actual,ref,rtol=1e-4,atol=1e-5)
np.testing.assert_allclose(actual.sum(axis=1),1,atol=1e-5)
print(f'{len(X)} real rows: C++ probabilities match NumPy; max error {np.max(abs(actual-ref)):.3g}')
