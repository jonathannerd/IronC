"""Verify the Linux UTC calendar against Python's independent Gregorian dates."""
from datetime import datetime, timedelta
from pathlib import Path
import platform
import random
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
build = Path(sys.argv[1]).resolve()
cc = Path(sys.argv[2]).resolve() if len(sys.argv)>2 else build/'ironc'
if platform.system()=='Linux' and platform.machine()=='x86_64':
    prefix=[]
elif shutil.which('qemu-x86_64'):
    prefix=['qemu-x86_64']
elif (root/'build/emulator/unicorn').is_dir():
    prefix=[sys.executable,root/'scripts/elf_runner.py']
else:
    sys.exit(77)

epoch = datetime(1970,1,1)
dates = {datetime(1,1,1),datetime(9999,12,31,23,59,59)}
rng = random.Random(951782400)
for year in (4,100,400,401,800,1582,1600,1700,1800,1900,1970,2000,2038,2100,2400,9999):
    for month in (1,3):
        for offset in (-86401,-86400,-1,0,1,86399):
            dates.add(datetime(year,month,1)+timedelta(seconds=offset))
for _ in range(1024):
    dates.add(epoch+timedelta(seconds=rng.randint(-62135596800,253402300799)))
stamps=[]
rows=[]
formatted=[]
for dt in sorted(dates):
    span=dt-epoch
    stamps.append(span.days*86400+span.seconds)
    rows.append((dt.year,dt.month,dt.day,dt.hour,dt.minute,dt.second,
                 dt.isoweekday()%7,dt.timetuple().tm_yday))
    iso,week,weekday=dt.isocalendar()
    formatted.append((f'{dt.year:04}-{dt.month:02}-{dt.day:02} {dt.hour:02}:{dt.minute:02}:{dt.second:02} '
                      f'{iso:04}-W{week:02}-{weekday} {iso%100:02} {dt:%U %W %j} +0000 UTC').encode())
src='''#include <time.h>
#include <wchar.h>
#include <unistd.h>
static long times[]={'''+','.join(f'{n}L' for n in stamps)+'''};
int main(void) {
  for(unsigned i=0;i<sizeof(times)/sizeof(times[0]);i++) {
    struct tm t;
    if (!gmtime_r(&times[i],&t) || t.tm_isdst || t.tm_gmtoff) return 1;
    int v[]={t.tm_year+1900,t.tm_mon+1,t.tm_mday,t.tm_hour,t.tm_min,t.tm_sec,t.tm_wday,t.tm_yday+1};
    if(write(1,v,sizeof(v))!=sizeof(v)) return 2;
    if(mktime(&t)!=times[i]) return 3;
    char buffer[80];
    size_t n=strftime(buffer,sizeof buffer,"%F %T %G-W%V-%u %g %U %W %j %z %Z",&t);
    if(!n || write(1,buffer,n)!=n) return 4;
    wchar_t wide[80];
    size_t count=wcsftime(wide,80,L"%F %T %G-W%V-%u %g %U %W %j %z %Z",&t);
    if(count!=n || wide[count]) return 5;
    for(size_t j=0;j<count;j++) if(wide[j]!=buffer[j]) return 6;
  }
  return 0;
}
'''
with tempfile.TemporaryDirectory(dir=build) as tmp:
    work=Path(tmp)
    (work/'dates.c').write_text(src)
    for level in ('-O0','-O1'):
        for file in (root/'tests/calendar.c',root/'tests/time_format.c',work/'dates.c'):
            exe=work/file.stem
            cmd=[cc,'--linux-static','--ld='+str(build/'iron-ld'),level,'--verify-each',
                 '-fintegrated-as',file,root/'runtime/calendar.c',build/'libiron.a','-o',exe]
            r=subprocess.run(cmd,capture_output=True,timeout=30)
            assert (r.returncode,r.stdout,r.stderr)==(0,b'',b''),r
            r=subprocess.run([*prefix,exe],capture_output=True,timeout=30)
            assert not r.returncode and not r.stderr,(file,r.returncode,r.stderr[:500])
            if file.stem!='dates':
                assert not r.stdout
            else:
                offset=0
                for stamp,row,text in zip(stamps,rows,formatted):
                    actual=struct.unpack_from('<8i',r.stdout,offset)
                    assert actual==row,(stamp,actual,row)
                    offset+=32
                    value=r.stdout[offset:offset+len(text)]
                    assert value==text,(stamp,value,text)
                    offset+=len(text)
                assert offset==len(r.stdout),(offset,len(r.stdout))
        print(level,len(rows),'UTC dates, byte and wide formatted weeks, inverse timestamps, range and buffer checks passed')
