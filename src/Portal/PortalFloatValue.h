#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

// Value geometry must not inherit SSE's DAZ/FTZ loss of float32 subnormals.
// These helpers leave the caller's floating-point control state unchanged.
// Compile numerical consumers with strict FP and use round-to-nearest.
namespace PortalFloatValue
{
    inline double Exact(float input)
    {
        std::uint32_t bits;std::memcpy(&bits,&input,sizeof(bits));
        const unsigned exponent=(bits>>23)&255u;
        if(exponent==255u)return std::numeric_limits<double>::quiet_NaN();
        if(exponent)return double(input); // normal inputs are unaffected by DAZ
        const unsigned significand=(bits&0x7fffffu)|(exponent?0x800000u:0);
        const double value=std::ldexp(double(significand),exponent?int(exponent)-150:-149);
        return bits&0x80000000u?-value:value;
    }
    inline float Rounded(double value)
    {
        const double magnitude=std::fabs(value);
        if(value==0||magnitude>=std::ldexp(1.,-126)||!std::isfinite(value))return float(value);
        // Subnormal float32 spacing is exactly 2^-149. Round the scaled
        // double to nearest, ties-to-even, then construct the representation.
        const double scaled=std::ldexp(magnitude,149),lower=std::floor(scaled);
        std::uint32_t bits=static_cast<std::uint32_t>(lower);
        if(scaled-lower>.5||(scaled-lower==.5&&(bits&1u)))++bits;
        if(std::signbit(value))bits|=0x80000000u;
        float result;std::memcpy(&result,&bits,sizeof(result));return result;
    }
}
