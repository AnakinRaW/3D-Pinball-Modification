// What the lamps take from FastLED, for the tests that run on the computer. FastLED's stub
// platform does not build under PlatformIO's native platform, so this stands in for the colors,
// the palettes and the curves, each computed as FastLED's lib8tion and colorutils compute them.
#pragma once
#include <cstdint>

using fract8 = uint8_t;

/// Scales @p i like lib8tion's scale8 with FASTLED_SCALE8_FIXED: 255 keeps a value whole.
///
/// @param i      The value to scale.
inline uint8_t scale8(uint8_t i, fract8 scale) {
    return uint8_t((uint16_t(i) * (1 + uint16_t(scale))) >> 8);
}

/// Scales @p i like lib8tion's scale8_video: a value above 0 stays above 0 while @p scale is above
/// 0.
///
/// @param i      The value to scale.
inline uint8_t scale8_video(uint8_t i, fract8 scale) {
    return i == 0 ? 0 : uint8_t(((uint16_t(i) * uint16_t(scale)) >> 8) + (scale != 0 ? 1 : 0));
}

/// Blends @p a and @p b like lib8tion's blend8: @p amountOfB 0 gives @p a, 255 gives @p b.
///
/// @param a          The first value.
/// @param b          The second value.
/// @param amountOfB  How much of @p b the result holds.
inline uint8_t blend8(uint8_t a, uint8_t b, uint8_t amountOfB) {
    uint16_t partial = uint16_t((a << 8) | b);
    partial = uint16_t(partial + b * amountOfB);
    partial = uint16_t(partial - a * amountOfB);
    return uint8_t(partial >> 8);
}

inline uint8_t triwave8(uint8_t in) {
    if (in & 0x80) {
        in = uint8_t(255 - in);
    }
    return uint8_t(in << 1);
}

inline uint8_t ease8InOutCubic(fract8 i) {
    const uint8_t ii = scale8(i, i);
    const uint8_t iii = scale8(ii, i);
    const uint16_t r1 = uint16_t(3 * uint16_t(ii) - 2 * uint16_t(iii));
    return (r1 & 0x100) ? 255 : uint8_t(r1);
}

inline uint8_t cubicwave8(uint8_t in) {
    return ease8InOutCubic(triwave8(in));
}

struct CRGB {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;

    CRGB() = default;
    constexpr CRGB(uint8_t r, uint8_t g, uint8_t b) : r(r), g(g), b(b) {}
    constexpr explicit CRGB(uint32_t code)
        : r(uint8_t(code >> 16)), g(uint8_t(code >> 8)), b(uint8_t(code)) {}

    CRGB& nscale8(uint8_t scale) {
        r = scale8(r, scale);
        g = scale8(g, scale);
        b = scale8(b, scale);
        return *this;
    }
    CRGB& nscale8_video(uint8_t scale) {
        r = scale8_video(r, scale);
        g = scale8_video(g, scale);
        b = scale8_video(b, scale);
        return *this;
    }

    bool operator==(const CRGB& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const CRGB& o) const { return !(*this == o); }
};

inline CRGB blend(const CRGB& p1, const CRGB& p2, fract8 amountOfP2) {
    return CRGB(blend8(p1.r, p2.r, amountOfP2), blend8(p1.g, p2.g, amountOfP2),
                blend8(p1.b, p2.b, amountOfP2));
}

typedef uint32_t TProgmemRGBPalette16[16];

/// FastLED's rainbow palette, colorpalettes.cpp
inline const TProgmemRGBPalette16 RainbowColors_p = {
    0xFF0000, 0xD52A00, 0xAB5500, 0xAB7F00, 0xABAB00, 0x56D500, 0x00FF00, 0x00D52A,
    0x00AB55, 0x0056AA, 0x0000FF, 0x2A00D5, 0x5500AB, 0x7F0081, 0xAB0055, 0xD5002B};

/// FastLED's further palettes, colorpalettes.cpp, with its named colors as their values
inline const TProgmemRGBPalette16 RainbowStripeColors_p = {
    0xFF0000, 0x000000, 0xAB5500, 0x000000, 0xABAB00, 0x000000, 0x00FF00, 0x000000,
    0x00AB55, 0x000000, 0x0000FF, 0x000000, 0x5500AB, 0x000000, 0xAB0055, 0x000000};
inline const TProgmemRGBPalette16 PartyColors_p = {
    0x5500AB, 0x84007C, 0xB5004B, 0xE5001B, 0xE81700, 0xB84700, 0xAB7700, 0xABAB00,
    0xAB5500, 0xDD2200, 0xF2000E, 0xC2003E, 0x8F0071, 0x5F00A1, 0x2F00D0, 0x0007F9};
inline const TProgmemRGBPalette16 HeatColors_p = {
    0x000000, 0x330000, 0x660000, 0x990000, 0xCC0000, 0xFF0000, 0xFF3300, 0xFF6600,
    0xFF9900, 0xFFCC00, 0xFFFF00, 0xFFFF33, 0xFFFF66, 0xFFFF99, 0xFFFFCC, 0xFFFFFF};
inline const TProgmemRGBPalette16 CloudColors_p = {
    0x0000FF, 0x00008B, 0x00008B, 0x00008B, 0x00008B, 0x00008B, 0x00008B, 0x00008B,
    0x0000FF, 0x00008B, 0x87CEEB, 0x87CEEB, 0xADD8E6, 0xFFFFFF, 0xADD8E6, 0x87CEEB};
inline const TProgmemRGBPalette16 LavaColors_p = {
    0x000000, 0x800000, 0x000000, 0x800000, 0x8B0000, 0x800000, 0x8B0000, 0x8B0000,
    0x8B0000, 0xFF0000, 0xFFA500, 0xFFFFFF, 0xFFA500, 0xFF0000, 0x8B0000, 0x000000};
inline const TProgmemRGBPalette16 OceanColors_p = {
    0x191970, 0x00008B, 0x191970, 0x000080, 0x00008B, 0x0000CD, 0x2E8B57, 0x008080,
    0x5F9EA0, 0x0000FF, 0x008B8B, 0x6495ED, 0x7FFFD4, 0x2E8B57, 0x00FFFF, 0x87CEFA};
inline const TProgmemRGBPalette16 ForestColors_p = {
    0x006400, 0x006400, 0x556B2F, 0x006400, 0x008000, 0x228B22, 0x6B8E23, 0x008000,
    0x2E8B57, 0x66CDAA, 0x32CD32, 0x9ACD32, 0x90EE90, 0x7CFC00, 0x66CDAA, 0x228B22};

/// Gets a palette color like colorutils' ColorFromPalette at full brightness with LINEARBLEND.
///
/// The upper four bits of @p index pick an entry, the lower four blend it into the next one, and
/// the last entry blends into the first.
///
/// @param index  The position in the palette.
inline CRGB ColorFromPalette(const TProgmemRGBPalette16& pal, uint8_t index) {
    const uint8_t hi4 = index >> 4;
    const uint8_t lo4 = index & 0x0F;
    CRGB entry(pal[hi4]);
    if (lo4 == 0) {
        return entry;
    }
    const CRGB next(pal[hi4 == 15 ? 0 : hi4 + 1]);
    const uint8_t f2 = uint8_t(lo4 << 4);
    const uint8_t f1 = uint8_t(255 - f2);
    return CRGB(uint8_t(scale8(entry.r, f1) + scale8(next.r, f2)),
                uint8_t(scale8(entry.g, f1) + scale8(next.g, f2)),
                uint8_t(scale8(entry.b, f1) + scale8(next.b, f2)));
}
