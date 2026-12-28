"""Check UTF code units against Python independently of the host wchar_t headers."""
from pathlib import Path
import random
import subprocess
import sys
import tempfile

cc = Path(sys.argv[1]).resolve()
ref = sys.argv[2]
rng = random.Random(11802)
points = [0xa0, 0x7ff, 0x800, 0xd7ff, 0xe000, 0xfffd, 0x10000, 0x10ffff]
while len(points) < 512:
    v = rng.randrange(0xa0, 0x110000)
    if not 0xd800 <= v <= 0xdfff and v not in points:
        points.append(v)

# Mix source UTF-8 with explicitly escaped input, including adjacent
# strings that acquire their encoding from a later token.
parts = []
for j, v in enumerate(points):
    if j % 2:
        parts.append(chr(v))
    else:
        parts.append(f"\\u{v:04X}" if v < 65536 else f"\\U{v:08X}")
data = "λ" + ''.join(map(chr, points)) + "\0"
source = "#include <stdio.h>\n"
body = ""
expected = b""
for prefix, ctype, codec in (("u8", "char", "utf-8"), ("u", "unsigned short", "utf-16-le"),
                             ("U", "unsigned", "utf-32-le"), ("L", "int", "utf-32-le")):
    name = "text" + prefix
    source += f'static {ctype} {name}[] = "λ"\n'
    for j in range(0,len(parts),16):
        source += prefix + '"' + ''.join(parts[j:j+16]) + '"\n'
    source += ";\n"
    body += f"if (fwrite({name},1,sizeof {name},stdout)!=sizeof {name})return 1;\n"
    expected += data.encode(codec)
source += "int main(void){\n" + body + "return 0;}\n"

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    path = work/"chars.c"
    path.write_text(source,encoding="utf-8")
    for name, tool in (("reference", [ref, "-std=c17"]), ("O0", [cc, "-O0"]),
                       ("O1", [cc, "-O1", "--verify-each", "-fintegrated-as"])):
        exe = work/name
        result = subprocess.run([*tool,path,"-o",exe],capture_output=True,timeout=45)
        if result.returncode or result.stdout or result.stderr:
            raise RuntimeError((tool,result.returncode,result.stderr[:2000]))
        output = subprocess.run([exe],capture_output=True,timeout=10,check=True)
        assert not output.stderr and len(output.stdout)==len(expected)
        for j,(a,b) in enumerate(zip(output.stdout,expected)):
            if a!=b:
                raise AssertionError((name,j,a,b))
        print(name, len(points), "Unicode scalars in four string types,", len(expected), "bytes matched")

    for n,seq in enumerate((b'\xc0\x80',b'\xe0\x9f\xbf',b'\xf0\x8f\xbf\xbf',b'\xff',
                            b'\xc2',b'\xf0\x90\x80',b'\xed\xa0\x80',b'\xf4\x90\x80\x80')):
        path.write_bytes(b'unsigned short data[]=u"'+seq+b'";\n')
        obj = work/f"bad-{n}.o"
        p = subprocess.run([cc,"-c",path,"-o",obj],capture_output=True,timeout=10)
        assert p.returncode==1 and not p.stdout and b'chars.c:1:' in p.stderr and not obj.exists(),(seq,p)
    print("8 malformed Unicode inputs rejected")
