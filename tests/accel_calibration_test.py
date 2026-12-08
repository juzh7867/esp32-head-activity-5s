import sys
from pathlib import Path
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from fit_accel_calibration import fit

def test_fit():
    expected_offset=np.array([.03,-.04,.78]); expected_scale=np.array([1.05,.95,1.02])
    truth=np.vstack((np.eye(3),-np.eye(3)))
    raw=truth/expected_scale+expected_offset
    order=[3,0,5,2,4,1]
    offset,scale,_,_=fit(raw[order],np.zeros((6,3)))
    np.testing.assert_allclose(offset,expected_offset);np.testing.assert_allclose(scale,expected_scale)
    try: fit(np.tile(raw[0],(6,1)),np.zeros((6,3)))
    except ValueError: pass
    else: raise AssertionError('duplicate poses accepted')
    try: fit(raw,np.full((6,3),.1))
    except ValueError: pass
    else: raise AssertionError('moving calibration accepted')

if __name__=='__main__':test_fit();print('Six-pose fitting validation checks passed')
