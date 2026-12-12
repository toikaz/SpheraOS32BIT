from PIL import Image
import sys

img = Image.open(sys.argv[1]).convert("RGB")
img = img.resize((320, 200), Image.Resampling.LANCZOS)
img = img.quantize(colors=256, method=Image.Quantize.MEDIANCUT)
img.save(sys.argv[2], format="BMP")
