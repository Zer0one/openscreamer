// SST-1 4x4 ordered dither in the rasterizer's logical screen coordinates.
int sst1_dither(int x, int y) {
    int lo = (((x ^ y) & 1) * 2) + (y & 1);
    int hi = (((x ^ y) & 2) + ((y >> 1) & 1));
    return lo * 4 + hi;
}

// The games use source alpha, destination colour and one as source factors.
// Destination factors are zero, one, source colour and inverse source alpha.
int sst1_write_channel(float incoming, float previous, int alpha, uint srcFactor,
                       uint dstFactor, int d, bool green) {
    int c = int(floor(clamp(incoming, 0.0, 1.0) * 255.0 + 0.5));
    if (srcFactor != 4u || dstFactor != 0u) {
        int dest = int(floor(previous * 255.0 + 0.5)) & (green ? 252 : 248);
        int bits = green ? 2 : 1;
        dest = ((dest << bits) + 15 - d) >> bits;
        int sourceTerm = srcFactor == 4u ? c :
            (c * (srcFactor == 2u ? dest + 1 : alpha + 1)) >> 8;
        int destTerm = dstFactor == 4u ? dest :
            dstFactor == 2u ? (dest * (c + 1)) >> 8 :
            dstFactor == 5u ? (dest * (256 - alpha)) >> 8 : 0;
        c = clamp(sourceTerm + destTerm, 0, 255);
    }
    if (green) return (((c << 2) - (c >> 4) + (c >> 6) + d) >> 4) << 2;
    return (((c << 1) - (c >> 4) + (c >> 7) + d) >> 4) << 3;
}


// Reciprocal-W from the SST-1 TMU. The input is 32.32 and the output
// has 15 fractional bits. Lookup uses the nine leading mantissa bits
// and the next eight bits interpolate adjacent reciprocal entries.
float sst1_texture_reciprocal(float q) {
    if (q <= 0.0) return 0.0;
    float fixedScale = q >= 1.0 ? 65536.0 : 4294967296.0;
    float fixedW = floor(q * fixedScale) / fixedScale;
    if (fixedW == 0.0) return 65536.0;
    int power;
    float mantissa = frexp(fixedW, power) * 2.0;
    uint position = uint((mantissa - 1.0) * 131072.0);
    uint index = position >> 8u;
    uint weight = position & 255u;
    uint left = 2147483648u / (512u + index);
    uint right = 2147483648u / (513u + index);
    uint reciprocal = (left * (256u - weight) + right * weight) >> 8u;
    return floor(float(reciprocal) * exp2(float(-6 - power))) / 32768.0;
}
