"""HUD panel images (docs\\HUD_PANEL_BUILD.md): python tools\\hud_panel_sheet.py <rundir> <field> [<field> ...]  reads <rundir>\\dump\\panel_<field>.ppm (premultiplied colour) and panelA_<field>.ppm (coverage)
and writes <rundir>\\p_<field>.png: the panel over a checkerboard. Own code; numpy + PIL."""
import sys
from PIL import Image
import numpy as np
d=sys.argv[1]
for f in sys.argv[2:]:
    C=Image.open(f'{d}/dump/panel_{f}.ppm'); A=Image.open(f'{d}/dump/panelA_{f}.ppm').convert('L')
    c=np.asarray(C,dtype=np.float32); a=np.asarray(A,dtype=np.float32)[...,None]/255
    yy,xx=np.mgrid[0:896,0:1280]; chk=np.where(((xx//16)+(yy//16))&1,200.0,90.0)[...,None]
    comp=(c+(1-a)*chk).clip(0,255).astype(np.uint8)
    Image.fromarray(comp).resize((960,672)).save(f'{d}/p_{f}.png')
    print(f,'coverage>0.02 %.3f'%(a>0.02).mean(),'opaque %.3f'%(a>0.98).mean())
