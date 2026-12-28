"""Compare exact constant bytes, including cases where rounding twice is wrong."""
from pathlib import Path
import sys
import random
import subprocess
import tempfile

compiler = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
rng = random.Random(76213)

def samples(single):
    width = 23 if single else 52
    low, high = (-126,127) if single else (-1022,1023)
    nums = ["0.0", "0x1p0", ".1", "1.e-03", "2.5E+1"]
    nums += ["1.000000059604644775390626", "1.000000059604644775390625",
             "1.000000059604644775390624", "0x1.00000100000000001p0"]
    nums += [f"0x1p{low-width}", f"0x1.00000000000000001p{low-width-1}",
             f"0x1p{low}", f"0x1.1234p{high}"]
    for i in range(256):
        n = rng.randrange(1, 10**30)
        nums.append(f"{n}e{rng.randrange(-35,37)-30 if single else rng.randrange(-307,308)-30}")
        exp = rng.randrange(low-width,high+1)
        nums.append(f"0x1.{n:x}p{exp}")
    return [s+"f" if single else s for s in nums]

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    values = [samples(True),samples(False)]
    file = work/"numbers.c"
    file.write_text('#include <stdio.h>\nstatic float a[] = {'+','.join(values[0])+
        '};\nstatic double b[] = {'+','.join(values[1])+
        '};\nint main(void){fwrite(a,1,sizeof a,stdout);fwrite(b,1,sizeof b,stdout);return 0;}')
    expected = None
    for name, tool in [("reference",[ref]),("candidate",[compiler,"-O1","-fintegrated-as","--verify-each"])]:
        exe=work/name
        r=subprocess.run([*tool,file,'-o',exe],capture_output=True,timeout=60)
        if r.returncode or r.stderr: raise RuntimeError((tool,r.stderr[:1500]))
        r=subprocess.run([exe],timeout=10,capture_output=True,check=True)
        assert not r.stderr and len(r.stdout)==4*len(values[0])+8*len(values[1])
        if expected is None:
            expected=r.stdout
        else:
            offset=0
            for literals,width in zip(values,[4,8]):
                for literal in literals:
                    obs=r.stdout[offset:offset+width]
                    want=expected[offset:offset+width]
                    assert obs==want,(literal,obs.hex(),want.hex())
                    offset+=width
    print(sum(map(len,values)), "binary32 and binary64 literal encodings matched")
