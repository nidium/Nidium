/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/SkiaContext.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "Core/Port.h"
#include "include/utils/SkParse.h"

namespace Nidium {
namespace Graphics {

static inline double calcHue(double temp1, double temp2, double hueVal)
{
    if (hueVal < 0.0)
        hueVal++;
    else if (hueVal > 1.0)
        hueVal--;

    if (hueVal * 6.0 < 1.0) return temp1 + (temp2 - temp1) * hueVal * 6.0;
    if (hueVal * 2.0 < 1.0) return temp2;
    if (hueVal * 3.0 < 2.0)
        return temp1 + (temp2 - temp1) * (2.0 / 3.0 - hueVal) * 6.0;

    return temp1;
}

static SkColor
makeRGBAFromHSLA(double hue, double saturation, double lightness, double alpha)
{
    const double scaleFactor = nextafter(256.0, 0.0);

    if (!saturation) {
        int greyValue = static_cast<int>(lightness * scaleFactor);
        return SkColorSetARGB(static_cast<int>(alpha * scaleFactor), greyValue,
                              greyValue, greyValue);
    }

    double temp2 = lightness < 0.5
                       ? lightness * (1.0 + saturation)
                       : lightness + saturation - lightness * saturation;
    double temp1 = 2.0 * lightness - temp2;

    return SkColorSetARGB(
        static_cast<int>(alpha * scaleFactor),
        static_cast<int>(calcHue(temp1, temp2, hue + 1.0 / 3.0) * scaleFactor),
        static_cast<int>(calcHue(temp1, temp2, hue) * scaleFactor),
        static_cast<int>(calcHue(temp1, temp2, hue - 1.0 / 3.0) * scaleFactor));
}

/*
    The arguments of a color function of CSS : up to 4 numbers, separated
    by commas, spaces or a slash, each one a percentage or not (a unit is
    skipped : hues are degrees). 0 when it can't be read.
*/
static int ParseColorArgs(const char *str, double values[4], bool percent[4])
{
    const char *p = strchr(str, '(');
    int count     = 0;

    if (!p) {
        return 0;
    }

    for (p++; *p && *p != ')';) {
        if (*p == ' ' || *p == '\t' || *p == ',' || *p == '/') {
            p++;
            continue;
        }

        char *end;
        double value = strtod(p, &end);

        if (end == p || count == 4 || !std::isfinite(value)) {
            return 0;
        }

        p              = end;
        percent[count] = (*p == '%');

        if (*p == '%') {
            p++;
        } else {
            while (isalpha(static_cast<unsigned char>(*p))) {
                p++;
            }
        }

        values[count++] = value;
    }

    return count;
}

static double ColorAlpha(int count, const double values[4], const bool percent[4])
{
    if (count < 4) {
        return 1.;
    }

    /* (The macro takes a value, not an expression) */
    double alpha = percent[3] ? values[3] / 100. : values[3];

    return nidium_clamp(alpha, 0., 1.);
}

static int HexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;

    return -1;
}

/*
    A color of CSS : #rgb, #rgba, #rrggbb, #rrggbbaa, rgb() and hsl() (with
    commas or spaces, an alpha that is a number or a percentage ; the
    saturation and the lightness are percentages, with the sign or
    without), the names, "transparent". Black when it can't be read, and
    transparent black for a function that can't.
*/
uint32_t SkiaContext::ParseColor(const char *str)
{
    SkColor color = SK_ColorBLACK;
    double values[4];
    bool percent[4];

    while (*str == ' ' || *str == '\t') {
        str++;
    }

    if (str[0] == '#') {
        int digits[8];
        int count = 0;

        for (const char *p = str + 1; *p && *p != ' '; p++, count++) {
            if (count == 8 || (digits[count] = HexDigit(*p)) < 0) {
                return color;
            }
        }

        switch (count) {
            case 3:
            case 4:
                return SkColorSetARGB(count == 4 ? digits[3] * 17 : 255, digits[0] * 17,
                                      digits[1] * 17, digits[2] * 17);
            case 6:
            case 8:
                return SkColorSetARGB(count == 8 ? digits[6] * 16 + digits[7] : 255,
                                      digits[0] * 16 + digits[1], digits[2] * 16 + digits[3],
                                      digits[4] * 16 + digits[5]);
            default:
                return color;
        }
    }

    if (strncasecmp(str, "rgb", 3) == 0) {
        int count = ParseColorArgs(str, values, percent);

        if (count < 3) {
            return 0;
        }

        auto channel = [&](int i) {
            double value = percent[i] ? values[i] * 2.55 : values[i];

            return static_cast<int>(lround(nidium_clamp(value, 0., 255.)));
        };

        return SkColorSetARGB(static_cast<int>(lround(ColorAlpha(count, values, percent) * 255.)),
                              channel(0), channel(1), channel(2));
    }

    if (strncasecmp(str, "hsl", 3) == 0) {
        int count = ParseColorArgs(str, values, percent);

        if (count < 3) {
            ndm_log(NDM_LOG_WARN, "Canvas", "Couldn't parse color");
            return 0;
        }

        double hue        = fmod(values[0], 360.);
        double saturation = values[1] / 100., lightness = values[2] / 100.;

        return makeRGBAFromHSLA((hue < 0 ? hue + 360. : hue) / 360.,
                                nidium_clamp(saturation, 0., 1.),
                                nidium_clamp(lightness, 0., 1.),
                                ColorAlpha(count, values, percent));
    }

    if (strncasecmp(str, "transparent", 11) == 0) {
        return 0;
    }

    /*
        A name, in whatever case it's written and with the spaces that may follow it : the table of Skia is in
        lower case and `SkParse::FindNamedColor()` compares it byte for byte over the whole string it's given,
        so "Moccasin", "RED" and "red " were all black until 2026-12-30, while CSS reads a keyword without
        regard for its case. The longest of them, "lightgoldenrodyellow", has 20 letters: what is longer, or
        what has anything else in it, is no name and stays black, as before.
    */
    char name[24];
    size_t length = 0;

    for (; length < sizeof(name) - 1; length++) {
        const char c = str[length];

        if (c >= 'a' && c <= 'z') {
            name[length] = c;
        } else if (c >= 'A' && c <= 'Z') {
            name[length] = c + ('a' - 'A');
        } else {
            break;
        }
    }

    name[length] = '\0';

    /* Only spaces may follow it, as only spaces could come before it */
    for (const char *rest = str + length; *rest; rest++) {
        if (*rest != ' ' && *rest != '\t') {
            return color;
        }
    }

    SkParse::FindColor(name, &color);

    return color;
}

} // namespace Graphics
} // namespace Nidium
