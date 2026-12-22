# PSNR between two PNG shots (RGB) and how many pixels differ by more than 3% in any channel;
# writes an amplified difference image when asked. Usage: imgdiff.py A.png B.png [DIFF.png]
import sys
import numpy as np
from PIL import Image

a = np.asarray(Image.open(sys.argv[1]).convert('RGB'), dtype=np.int32)
b = np.asarray(Image.open(sys.argv[2]).convert('RGB'), dtype=np.int32)
if a.shape != b.shape:
    print(f'size differs: {a.shape} vs {b.shape}')
    sys.exit(1)
d = np.abs(a - b)
mse = float((d * d).mean())
psnr = 'inf' if mse == 0 else f'{10 * np.log10(255 * 255 / mse):.1f}'
off = int((d.max(axis=2) > 255 * 0.03).sum())
print(f'PSNR {psnr} dB, pixels off by more than 3%: {off}, max channel difference {int(d.max())}')
if len(sys.argv) > 3:
    Image.fromarray(np.clip(d * 8, 0, 255).astype(np.uint8)).save(sys.argv[3])
