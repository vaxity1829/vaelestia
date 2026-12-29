#pragma once

// Material 3 style colour schemes from a few seed colours. Tones are CIE L* as
// in Material; hue and chroma are OKLCH, which is close enough to Material's HCT
// for a desktop theme and needs no library.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace palette {

struct Tint {
    double hue = 0;    // degrees
    double chroma = 0; // OKLCH
};

constexpr double kPi = 3.14159265358979323846;

inline double toLinear(double channel) {
    return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
}

inline double fromLinear(double channel) {
    return channel <= 0.0031308 ? channel * 12.92 : 1.055 * std::pow(channel, 1 / 2.4) - 0.055;
}

inline Tint tintOfLinear(double r, double g, double b) {
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    const double a = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
    const double bb = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
    double hue = std::atan2(bb, a) * 180 / kPi;
    if (hue < 0)
        hue += 360;
    return { hue, std::hypot(a, bb) };
}

inline Tint tintOf(unsigned rgb) {
    return tintOfLinear(toLinear((rgb >> 16 & 255) / 255.0), toLinear((rgb >> 8 & 255) / 255.0),
        toLinear((rgb & 255) / 255.0));
}

// CIE L* of an sRGB colour.
inline double toneOf(unsigned rgb) {
    const double y = 0.2126 * toLinear((rgb >> 16 & 255) / 255.0) + 0.7152 * toLinear((rgb >> 8 & 255) / 255.0)
        + 0.0722 * toLinear((rgb & 255) / 255.0);
    return y > 0.008856 ? 116 * std::cbrt(y) - 16 : 903.3 * y;
}

inline std::string hex(unsigned rgb) {
    char text[8];
    std::snprintf(text, sizeof(text), "%06x", rgb & 0xffffff);
    return text;
}

// The colour of this tint at a tone, with as much of the chroma as sRGB holds.
inline std::string at(const Tint& tint, double tone) {
    tone = std::clamp(tone, 0.0, 100.0);
    if (tone <= 0)
        return "000000";
    if (tone >= 100)
        return "ffffff";
    const double y = tone > 8 ? std::pow((tone + 16) / 116, 3) : tone / 903.3;
    const double lightness = std::cbrt(y);

    double rgb[3];
    const auto convert = [&](double chroma) {
        const double a = chroma * std::cos(tint.hue * kPi / 180);
        const double b = chroma * std::sin(tint.hue * kPi / 180);
        const double l = std::pow(lightness + 0.3963377774 * a + 0.2158037573 * b, 3);
        const double m = std::pow(lightness - 0.1055613458 * a - 0.0638541728 * b, 3);
        const double s = std::pow(lightness - 0.0894841775 * a - 1.2914855480 * b, 3);
        rgb[0] = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
        rgb[1] = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
        rgb[2] = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
        return std::all_of(rgb, rgb + 3, [](double v) { return v >= -0.0005 && v <= 1.0005; });
    };
    if (!convert(tint.chroma)) {
        double low = 0, high = tint.chroma;
        for (int i = 0; i < 16; ++i) {
            const double middle = (low + high) / 2;
            (convert(middle) ? low : high) = middle;
        }
        convert(low);
    }
    unsigned result = 0;
    for (double channel : rgb)
        result = result << 8 | static_cast<unsigned>(std::lround(std::clamp(fromLinear(std::clamp(channel, 0.0, 1.0)), 0.0, 1.0) * 255));
    return hex(result);
}

struct Seeds {
    Tint primary, secondary, tertiary, neutral;
    double darkSurface = 6;   // tone of the background in dark mode
    double lightSurface = 98; // and in light mode
};

// The launcher's "variant" action. "tonalspot" leaves the seeds as they are.
inline Seeds withVariant(Seeds seeds, const std::string& variant) {
    const auto scale = [](Tint& tint, double factor) { tint.chroma *= factor; };
    const auto turn = [](Tint& tint, double degrees) { tint.hue = std::fmod(tint.hue + degrees + 360, 360); };
    Tint* accents[] = { &seeds.primary, &seeds.secondary, &seeds.tertiary };

    if (variant == "vibrant") {
        for (Tint* tint : accents)
            tint->chroma = std::max(tint->chroma * 1.7, 0.16);
        scale(seeds.neutral, 1.6);
    } else if (variant == "expressive") {
        turn(seeds.primary, 240);
        turn(seeds.secondary, 15);
        turn(seeds.tertiary, 120);
        scale(seeds.secondary, 1.5);
    } else if (variant == "fidelity" || variant == "content") {
        for (Tint* tint : accents)
            tint->chroma = std::max(tint->chroma * (variant == "fidelity" ? 1.4 : 1.25), 0.06);
    } else if (variant == "fruitsalad") {
        turn(seeds.primary, -50);
        turn(seeds.secondary, -50);
        scale(seeds.primary, 1.3);
        scale(seeds.secondary, 2.0);
        scale(seeds.neutral, 1.5);
    } else if (variant == "rainbow") {
        seeds.primary.chroma = std::max(seeds.primary.chroma, 0.12);
        turn(seeds.tertiary, 60);
        seeds.neutral.chroma = 0;
    } else if (variant == "neutral") {
        for (Tint* tint : accents)
            scale(*tint, 0.3);
        scale(seeds.neutral, 0.3);
    } else if (variant == "monochrome") {
        for (Tint* tint : accents)
            tint->chroma = 0;
        seeds.neutral.chroma = 0;
    }
    return seeds;
}

using Colours = std::vector<std::pair<std::string, std::string>>;

inline Colours build(const Seeds& seeds, bool light) {
    Colours out;
    const auto add = [&out](const std::string& name, const std::string& colour) { out.emplace_back(name, colour); };
    const auto pick = [light](double dark, double bright) { return light ? bright : dark; };

    const Tint neutral = seeds.neutral;
    const Tint variant{ neutral.hue, neutral.chroma * 1.5 + (neutral.chroma > 0 ? 0.004 : 0) };
    const Tint error{ 27, 0.19 };
    const Tint success{ 152, 0.06 };

    const std::pair<const char*, Tint> keys[] = { { "primary", seeds.primary }, { "secondary", seeds.secondary },
        { "tertiary", seeds.tertiary } };
    for (const auto& [name, tint] : keys)
        add(std::string(name) + "_paletteKeyColor", at(tint, 55));
    add("neutral_paletteKeyColor", at(neutral, 50));
    add("neutral_variant_paletteKeyColor", at(variant, 50));

    const double s = light ? seeds.lightSurface : seeds.darkSurface;
    add("background", at(neutral, s));
    add("onBackground", at(neutral, pick(91, 10)));
    add("surface", at(neutral, s));
    add("surfaceDim", at(neutral, pick(s, s - 11)));
    add("surfaceBright", at(neutral, pick(s + 19, s)));
    add("surfaceContainerLowest", at(neutral, pick(std::max(s - 3, 0.0), std::min(s + 2, 100.0))));
    add("surfaceContainerLow", at(neutral, pick(s + 4, s - 2)));
    add("surfaceContainer", at(neutral, pick(s + 6, s - 4)));
    add("surfaceContainerHigh", at(neutral, pick(s + 11, s - 6)));
    add("surfaceContainerHighest", at(neutral, pick(s + 16, s - 8)));
    add("onSurface", at(neutral, pick(91, 10)));
    add("surfaceVariant", at(variant, pick(std::max(30.0, s + 18), 90)));
    add("onSurfaceVariant", at(variant, pick(81, 30)));
    add("inverseSurface", at(neutral, pick(90, 20)));
    add("inverseOnSurface", at(neutral, pick(20, 95)));
    add("outline", at(variant, pick(62, 50)));
    add("outlineVariant", at(variant, pick(std::max(30.0, s + 18), 80)));
    add("shadow", "000000");
    add("scrim", "000000");
    add("surfaceTint", at(seeds.primary, pick(80, 40)));
    add("inversePrimary", at(seeds.primary, pick(40, 80)));

    const std::pair<const char*, Tint> accents[] = { { "primary", seeds.primary }, { "secondary", seeds.secondary },
        { "tertiary", seeds.tertiary }, { "error", error }, { "success", success } };
    for (const auto& [name, tint] : accents) {
        std::string capital = name;
        capital[0] = static_cast<char>(capital[0] - 'a' + 'A');
        add(name, at(tint, pick(80, 40)));
        add("on" + capital, at(tint, pick(20, 100)));
        add(std::string(name) + "Container", at(tint, pick(30, 90)));
        add("on" + capital + "Container", at(tint, pick(90, 10)));
    }
    for (const auto& [name, tint] : keys) {
        std::string capital = name;
        capital[0] = static_cast<char>(capital[0] - 'a' + 'A');
        add(std::string(name) + "Fixed", at(tint, 90));
        add(std::string(name) + "FixedDim", at(tint, 80));
        add("on" + capital + "Fixed", at(tint, 10));
        add("on" + capital + "FixedVariant", at(tint, 30));
    }

    // Terminal colours: black, red, green, yellow, blue, magenta, cyan, white.
    const double hues[] = { 25, 145, 90, 260, 330, 200 };
    for (int bright = 0; bright < 2; ++bright) {
        const int base = bright * 8;
        add("term" + std::to_string(base), at(neutral, bright ? pick(62, 45) : pick(22, 30)));
        for (int i = 0; i < 6; ++i) {
            const Tint tint{ hues[i], seeds.neutral.chroma == 0 && seeds.primary.chroma == 0 ? 0.0 : 0.12 };
            add("term" + std::to_string(base + i + 1), at(tint, bright ? pick(80, 36) : pick(70, 46)));
        }
        add("term" + std::to_string(base + 7), at(neutral, bright ? pick(98, 75) : pick(86, 60)));
    }
    return out;
}

inline void set(Colours& colours, const std::string& name, const std::string& value) {
    for (auto& entry : colours) {
        if (entry.first == name)
            entry.second = value;
    }
}

} // namespace palette
