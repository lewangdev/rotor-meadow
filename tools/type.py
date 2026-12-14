"""Compile captions to two-bit masks. No run-time fonts on the board."""
from pathlib import Path
import os
from PIL import ImageFont

folder = Path(os.environ.get('MEADOW_FONT_DIR', Path.home()/'Library/Fonts'))
labels = """
logo 22 Rotor Meadow
brand 10 S K Y    P A T R O L
start 15 Launch
guide 15 Guide
scenic 15 Flyover
options 15 Settings
best 12 Best
controls 12 Up/Down   OK to select
confirm 12 Up/Down to choose   OK to edit
adjust 12 Up/Down to adjust   OK to save
back 15 Back
volume 14 Volume
brightness 14 Brightness
time 14 Screen off
settings 21 Settings
sec30 14 30 sec
sec60 14 1 min
sec120 14 2 min
sec300 14 5 min
never 14 Never
note 12 Screen stays on during flights
resume 15 Resume
home 15 Main menu
pause 22 Paused
hold 12 Hold OK to pause
up 13 Up/Down to move. Hold to glide.
ok 13 At full power, tap OK to clear shots.
dodge 13 Auto-fire is on. Dodge red shots.
rest 13 Hold OK to pause. Pick Settings.
power 13 Blue restores power. Green repairs.
manual 21 Flight guide
return 12 OK to return
retry 15 Try again
victory 22 Sky Guardian
loss 22 Flight over
refit 20 Pick an upgrade
burst 14 Burst
wing 14 Wing
armor 14 Armor
fast 13 Fire faster
assist 13 Add a wingman
repair 13 +2 armor, full repair
next 12 Up/Down to pick   OK to launch
points 12 Score
chain 12 Top streak
kills 12 Kills
new 12 New best!
score 12 Score
full 12 OK   Pulse
charge 12 Power
phase1 16 Blossom
phase2 16 Moonrise
phase3 16 Red Sky
enemy1 12 Helios
enemy2 12 Moth
enemy3 12 Ember
warning 15 Boss alert
opening 12 Up/Down to move    OK for pulse
ready 12 Stage
ok_key 12 OK
skip 13 Skip
""".strip()
out = ['// Generated caption bitmaps from Source Han Sans CN, tools/type.py.']
names=set()
# Layout limits in pixels for the 320 by 240 English menu and in-flight HUD.
limits = {}
for group, limit in [
    ('logo',163),('brand',125),('start guide scenic options',71),
    ('controls',143),('confirm adjust note next',221),('best',29),
    ('back volume brightness time',79),('settings manual refit',200),
    ('sec30 sec60 sec120 sec300 never',70),('resume home retry',94),
    ('pause',122),('up ok dodge rest power',235),('return',135),
    ('victory loss',182),('burst wing armor',57),('fast assist repair',130),
    ('points',75),('new',106),('chain',68),('kills',37),('score',38),
    ('full charge',59),('phase1 phase2 phase3',88),('enemy1 enemy2 enemy3',49),
    ('warning',83),('opening hold',239),('ready',40),('ok_key',26),('skip',32)]:
    for key in group.split(): limits[key] = limit
for line in labels.splitlines():
    name,sz,text=line.split(' ',2)
    assert name not in names
    names.add(name)
    size=int(sz)
    font=ImageFont.truetype(str(folder/('SourceHanSansCN-Heavy.otf' if size>=15 or name=='brand' else 'SourceHanSansCN-Medium.otf')),size)
    unknown=font.getmask(chr(0x10ffff))
    for char in set(text)-{' '}:
        g=font.getmask(char)
        assert max(g)>0 and (g.size,bytes(g))!=(unknown.size,bytes(unknown)),char
    raw=font.getmask(text)
    w,h=raw.size
    values=list(raw)
    rows=[values[j*w:(j+1)*w] for j in range(h)]
    while not any(rows[-1]): rows.pop()
    while not any(rows[0]): rows.pop(0)
    h=len(rows)
    assert w<=limits[name] and h<=43,(name,w,h)
    a=[min(3,(v+40)//85) for row in rows for v in row]+[0,0,0]
    data=[sum(a[j+k]<<(2*k) for k in range(4)) for j in range(0,w*h,4)]
    out.append('static const uint8_t bits_'+name+'[]={')
    for j in range(0,len(data),24): out.append('    '+','.join(map(str,data[j:j+24]))+',')
    out.append('};\nstatic const Label l_'+name+'={%d,%d,bits_%s};'%(w,h,name))
(Path(__file__).resolve().parents[1]/'main'/'type.inc').write_text('\n'.join(out)+'\n')
print('Verified',len(names),'captions')
