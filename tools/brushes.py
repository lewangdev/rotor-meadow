#!/usr/bin/env python3
"""Precompute compact 2-D grass stroke offsets and light ramps."""
from pathlib import Path
from random import Random
main=Path(__file__).resolve().parents[1]/'main'
rng=Random(9021)
grass=[
    0x0108,0x0129,0x0149,0x0169,0x0189,0x01aa,0x01c9,0x01e9,
    0x0209,0x0229,0x0249,0x0269,0x0289,0x02a9,0x02c9,0x02e9,
    0x0309,0x0b29,0x0b49,0x1369,0x1389,0x1ba9,0x23c9,0x23e9,
    0x2c09,0x3429,0x3449,0x3c69,0x4489,0x4ca9,0x54c9,0x5ce9,
    0x6509,0x6d29,0x754a,0x7d6a,0x858a,0x8daa,0x95cb,0x9deb,
    0xa60b,0xae2b,0xb64c,0xbe6c,0xc68d,0xcead,0xd6ce,0xdeee,
    0xe6ef,0xeeeF,0xf6f0,0xf711,0xff32,0xff53,0xff74,0xff75,
    0xff76,0xff97,0xff98,0xff99,0xffba,0xffbb,0xffdc,0xffdd,
]
stone=[
    0x08e6,0x1126,0x1927,0x2187,0x29c9,0x31e9,0x3249,0x424b,
    0x428a,0x4aab,0x52ec,0x5b0c,0x5b4d,0x636d,0x6bae,0x73ef,
    0x7c10,0x8430,0x8c91,0x94b2,0x9cf3,0xad54,0xb5b5,0xced9,
    0x3346,0x4be6,0x74ca,0x7d09,0x8d69,0xadca,0xbe4c,0xd6ce,
]
water=[
    0x0107,0x0128,0x0149,0x0169,0x018a,0x01aa,0x01cb,0x01eb,
    0x020c,0x022c,0x024d,0x026d,0x028e,0x02ae,0x02cf,0x02ef,
    0x0310,0x0330,0x0351,0x0371,0x0391,0x03b2,0x03d2,0x03f3,
    0x0413,0x0c34,0x0c54,0x1475,0x1cb5,0x24f6,0x3577,0x45b8,
]
def clamp(x): return min(63,max(0,x))
with (main/'brushes.inc').open('w') as f:
    print('static FAST_DATA const uint16_t ramp[72][128]={',file=f)
    for bias in range(-36,36):
        pal=[grass[clamp(i+bias)] for i in range(64)] + stone + [water[min(31,max(0,i+bias//5))] for i in range(32)]
        print('    {'+','.join(map(str,pal))+'},',file=f)
    print('};',file=f)
    print('static FAST_DATA const uint16_t blade_ink[128]={',file=f)
    print(','.join(str(grass[clamp(i-40)]) for i in range(128)),file=f)
    print('};',file=f)
    print('static const int16_t brushes[14][18][8][4][3]={',file=f)
    for dy in range(-7,7):
        print(' {',file=f)
        for dx in range(-9,9):
            rng.seed(9021)
            print('   {',file=f)
            for j in range(8):
                print('     {',file=f,end='')
                for i in range(4):
                    x=i%2*2+rng.randrange(2)
                    y=i//2*2+rng.randrange(2)
                    a=dx*(5+i)/7+rng.choice([-.5,0,0,.5])
                    b=dy*(5+i)/7+rng.choice([-.5,0,0,.5])
                    def off(r):
                        u,v=round(a*r)+x,round(b*r)+y
                        assert -12<=u<=14 and -10<=v<=10
                        return u+320*v
                    print('{%d,%d,%d},'%(off(.34),off(.69),off(1)),file=f,end='')
                print('},',file=f)
            print('   },',file=f)
        print(' },',file=f)
    print('};',file=f)
