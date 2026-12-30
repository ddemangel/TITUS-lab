"""Private oracle using independent rational arithmetic, seeded for repeatability."""
from fractions import Fraction
from random import Random
import tempfile, sys, pathlib, subprocess, os
rng=Random(316)
compiler=pathlib.Path(sys.argv[1]).resolve()
def decimal(v):
    if v<0:
        mag=decimal(-v)
        return mag if mag=='precision' else '-'+mag
    n=v.numerator*10**28
    q,r=divmod(n,v.denominator)
    if r or q>=10**66:return 'precision'
    digits=str(q).zfill(29)
    return (digits[:-28]+'.'+digits[-28:]).rstrip('0').rstrip('.')
with tempfile.TemporaryDirectory() as d:
    tests=0
    for group in range(12):
        src=pathlib.Path(d)/f'group{group}.titus'
        lines=[];answers=[]
        for i in range(100):
            def value():return Fraction(rng.randrange(-10**12,10**12),10**rng.randrange(0,20))
            x=value();y=value()
            if i%7==0:y=Fraction(1,8)
            op='+-*/'[i%4]
            a,b=decimal(x),decimal(y)
            if '.' not in a:a+='.0'
            if '.' not in b:b+='.0'
            z={'+':x+y,'-':x-y,'*':x*y,'/':x/y if y else None}[op]
            answers.append(decimal(z) if z is not None else 'precision')
            lines += ['try',f'  print ({a}) {op} ({b})','catch e','  print "precision"']
        src.write_text('\n'.join(lines)+'\n')
        for mode in ('run','direct','c11'):
            if mode=='run':cmd=[compiler,'run',src]
            else:
                exe=src.with_suffix('.'+mode+('.exe' if os.name=='nt' else ''))
                subprocess.run([compiler,'build',src,*(['--target','c11'] if mode=='c11' else []),'-o',exe],check=True)
                cmd=[exe]
            result=subprocess.check_output(cmd,text=True).splitlines()
            if result!=answers:
                for idx,(real,ref) in enumerate(zip(result,answers)):
                    if real!=ref: raise RuntimeError((mode,lines[idx*4+1],real,ref))
                raise RuntimeError('missing result')
        tests+=len(answers)
print(tests,'rational oracle cases passed on all three engines')
