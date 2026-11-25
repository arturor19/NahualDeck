import sys
from PIL import Image
im=Image.open(sys.argv[1]).convert('RGB')
# the tab bar (y~50) of the deck screen has lighter pixels than the splash background
px=[im.getpixel((x,50)) for x in range(150,1200,40)]
sys.exit(0 if max(sum(p)/3 for p in px)>50 else 1)
