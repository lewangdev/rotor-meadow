"""Compile captions to two-bit masks. No run-time fonts on the board."""
from pathlib import Path
import os
from PIL import ImageFont

folder = Path(os.environ.get('MEADOW_FONT_DIR', Path.home()/'Library/Fonts'))
labels = """
logo 40 风起樱谷
brand 10 R O T O R    M E A D O W
start 15 开始出击
guide 15 飞行指南
scenic 15 自由观景
options 15 系统设置
best 12 最佳
controls 12 上下选择    确定进入
confirm 12 上下选择    确定调整
adjust 12 上键增加    下键减少    确定保存
back 15 返回
volume 15 音量
brightness 15 亮度
time 15 息屏
settings 21 系统设置
sec30 14 30 秒
sec60 14 1 分钟
sec120 14 2 分钟
sec300 14 5 分钟
never 14 常亮
note 12 战斗与观景时保持亮屏
resume 15 继续飞行
home 15 返回首页
pause 22 飞行暂停
hold 12 长按确定暂停
up 14 上下键切换航道，长按连续移动
ok 14 自动开火，能量满时按确定清弹
dodge 14 避开红色弹幕，抢在红线亮起前换道
rest 14 长按确定暂停，可随时调整设置
power 14 蓝色补充能量，绿色修复装甲
manual 21 飞行指南
return 12 按确定返回
retry 15 重新出击
victory 24 樱谷守护者
loss 24 飞行结束
refit 21 选一项强化
burst 15 疾风
wing 15 僚机
armor 15 重装
fast 13 缩短自动射击间隔
assist 13 增加一架伴飞僚机
repair 13 装甲上限加二并回满
next 12 上下选择    确定飞往下一关
points 12 本局得分
chain 12 最高连击
kills 12 击破
new 12 新纪录
score 12 得分
full 12 确定清弹
charge 12 蓄能
phase1 20 樱风草原
phase2 20 月影溪谷
phase3 20 赤霞天际
enemy1 12 日轮
enemy2 12 夜蛾
enemy3 12 赤羽
warning 16 首领接近
opening 12 上下换道    自动射击    确定清弹
ready 12 关卡
ok_key 12 确定
skip 13 跳过
""".strip()
out = ['// Generated caption bitmaps from Source Han Sans CN, tools/type.py.']
names=set()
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
    assert w<=260 and h<=43,(name,w,h)
    a=[min(3,(v+40)//85) for row in rows for v in row]+[0,0,0]
    data=[sum(a[j+k]<<(2*k) for k in range(4)) for j in range(0,w*h,4)]
    out.append('static const uint8_t bits_'+name+'[]={')
    for j in range(0,len(data),24): out.append('    '+','.join(map(str,data[j:j+24]))+',')
    out.append('};\nstatic const Label l_'+name+'={%d,%d,bits_%s};'%(w,h,name))
(Path(__file__).resolve().parents[1]/'main'/'type.inc').write_text('\n'.join(out)+'\n')
print('Verified',len(names),'captions')
