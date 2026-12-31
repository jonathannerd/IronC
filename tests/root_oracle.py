"""Exact integer reference for binary32, binary64 and x87 roots and magnitudes."""
import math

def root_checks(data,reference=None):
    """Round sqrt(n*2**e) by comparing the exact square of a midpoint."""
    # Treat every finite input as an integer times a power of two.
    # A monotone rank removes the explicit x87 integer bit, making the
    # largest subnormal and the smallest normal one step apart.
    assert len(data)==768*5*22
    worst = [0,0,0]
    offset=0
    for j in range(768):
        for size,p,bias in ((4,24,127),(8,53,1023),(10,64,16383)):
            hidden=1<<(p-1)
            explicit=int(size==10)
            def unpack(raw):
                exp=raw>>(p-1+explicit)
                assert exp<=2*bias+1
                if explicit:
                    assert bool(raw&hidden)==bool(exp)
                return raw&(hidden-1),exp
            def read(i):
                start=offset+i*size
                field=data[start:start+size]
                if reference is not None and i<3:
                    assert field==reference[start:start+size],(j,p,i,field.hex(),reference[start:start+size].hex())
                return unpack(int.from_bytes(field,'little'))
            def value(i):
                f,e=read(i)
                return f+(hidden if e else 0),max(1,e)-bias-p+1
            def rank(i):
                f,e=read(i)
                return e*hidden+f
            def expected(n,e):
                if not n:
                    return 0
                exponent=max(1-bias,(n.bit_length()-1+e)//2)
                shift=e-2*(exponent-p+1)
                num=n<<max(shift,0)
                den=1<<max(-shift,0)
                r=math.isqrt(num//den)
                cmp=4*num-(2*r+1)**2*den
                r+=int(cmp>0 or (cmp==0 and r%2))
                return min((2*bias+1)*hidden,(exponent+bias-1)*hidden+r)
            x,ex=value(0)
            y,ey=value(1)
            common=min(ex,ey)
            square=(x<<(ex-common))**2+(y<<(ey-common))**2
            length=expected(square,2*common)
            for i,want in enumerate((expected(x,ex),length,length)):
                error=abs(rank(i+2)-want)
                assert error<=(0 if i==0 else 2),(j,p,i,error,rank(i+2),want)
                worst[i]=max(worst[i],error)
            offset+=size*5
    return worst
