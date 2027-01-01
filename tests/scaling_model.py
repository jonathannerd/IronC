"""Generate the scale.c wire format directly from integer significands."""
import struct


def scaling_model():
    data = bytearray()
    for width, precision, bias in [(4,24,127),(8,53,1023),(10,64,16383)]:
        top = 1 << (precision-1)
        minimum = 2-bias
        maximum = 1+bias
        explicit = int(width==10)

        def encode(m, field, negative):
            # x87 stores the leading bit, including for infinity.
            bits = field << (precision-1+explicit)
            bits |= m if explicit else m & (top-1)
            bits |= negative << (width*8-1)
            return bits.to_bytes(width,'little')

        def record(m, power, negative):
            # Value m * 2**(power-precision). Divide just once when
            # rounding to a multiple of the smallest subnormal.
            if power < minimum:
                unit = 1 << (minimum-power)
                m, rem = divmod(m,unit)
                if 2*rem > unit or (2*rem == unit and m%2):
                    m += 1
                power = minimum
            if not m or power > maximum:
                z = encode(top,2*bias+1,negative) if m else encode(0,0,negative)
                return z+z+bytes(width+8)

            field = power+bias-1 if m>=top else 0
            value = encode(m,field,negative)
            shift = precision-m.bit_length()
            exponent = power-shift
            fraction = encode(m<<shift,bias-1,negative)
            k = exponent-1
            length = abs(k).bit_length()
            log = encode(abs(k)<<(precision-length),bias+length-1,k<0) if k else bytes(width)
            return value+fraction+log+struct.pack('<ii',exponent,k)

        powers = [maximum+1,maximum,maximum-1,1,0,-1,minimum+1]
        powers.extend(minimum-j for j in range(precision+3))
        for power in powers:
            for m in [top,top+1,5*top//4,3*top//2,3*top//2+2,2*top-1]:
                for negative in (0,1):
                    data.extend(record(m,power,negative))
    return bytes(data)
