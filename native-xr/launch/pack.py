"""Pack global albedo and a seamless turbulence field in one mipmapped RGBA8 texture."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image

source = Image.open(Path(__file__).with_name("bluemarble-2048.png"))
assert source.size == (2048, 1024)
rng = np.random.default_rng(102)
# A periodic coloured noise spectrum. One channel shared by vapour, gas
# filaments, stars and the topography on the second planet.
h, w = 1024, 2048
r = np.fft.fftfreq(h)[:, None]**2 + np.fft.rfftfreq(w)[None, :]**2
signal = np.fft.rfft2(rng.standard_normal((h,w)))
field = np.fft.irfft2(signal * (r + .000075)**(-.78))
channel = np.clip((field-field.mean())*47/field.std()+128,0,255).astype(np.uint8)
image = Image.merge('RGBA', (*source.split(), Image.fromarray(channel)))
with open(sys.argv[1], 'wb') as out:
    while True:
        out.write(image.tobytes())
        if image.size == (1,1):
            break
        # Filter channels independently, the fourth channel is data, not opacity.
        size = tuple(max(1,s//2) for s in image.size)
        image = Image.merge('RGBA', [c.resize(size,Image.Resampling.BOX) for c in image.split()])
