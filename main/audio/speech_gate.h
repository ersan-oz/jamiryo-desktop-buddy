#pragma once
#include <cstdint>

namespace speech_gate {
// 16 ms of DC-removed, 16 kHz mono. Check for several frames with a
// repeating waveform, as in a vowel. Never estimate or store a voice ID.
constexpr bool periodic(const int16_t (&pcm)[256])
{
    for (unsigned lag=36; lag<=184; lag+=2) {
        int32_t left=0, right=0, dot=0;
        for (unsigned i=0; i+lag<256; i+=2) {
            // At most 110 products, each <= 2048^2.
            const int a=pcm[i]/16, b=pcm[i+lag]/16;
            left+=a*a; right+=b*b; dot+=a*b;
        }
        if (dot>0 && float(dot)*dot > 0.36f*float(left)*right) return true;
    }
    return false;
}

struct Evidence {
    unsigned clear=0, voiced=0, motor=0;
    constexpr void add(bool moving, bool vowel)
    {
        if (moving) { ++motor; return; }
        ++clear;
        if (vowel) ++voiced;
    }
    // A brief click, intermittent fan noise, or a moving gear on its own
    // must not become a new USER turn. A little overlap is fine.
    constexpr bool enough() const { return clear>=15 && voiced>=5; }
};
}
