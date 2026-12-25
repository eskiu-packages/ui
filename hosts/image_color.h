// An image's color, turned and strengthened (Style.hue and Style.saturation, props 92 and 93):
// one matrix over its sRGB channels on every host, so they all draw the same colors. The web
// (hosts/web/style.mjs) and Android (hosts/android/UiStyle.java) have the same formula.
#ifndef UI_IMAGE_COLOR_H
#define UI_IMAGE_COLOR_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>

// Rows are the red, green and blue drawn, columns the image's; false when it is the identity.
// The luminance stays (CSS's hue-rotate and saturate, in one step: no clamp between them).
static inline bool ui_image_matrix(int hue, int saturation, float m[9]) {
    static const double luma[3] = {0.213, 0.715, 0.072};
    static const double turn[9] = {-0.213, -0.715, 0.928, 0.143, 0.140, -0.283, -0.787, 0.715, 0.072};
    double angle = (hue % 360) * 3.14159265358979323846 / 180.0;
    double s = saturation < 0 ? 0 : saturation / 100.0, c = s * cos(angle), n = s * sin(angle);
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 3; col++) {
            m[row * 3 + col] = (float)(luma[col] + c * ((row == col ? 1 : 0) - luma[col]) + n * turn[row * 3 + col]);
        }
    }
    return hue % 360 != 0 || saturation != 100;
}

// The matrix over `count` pixels of 8-bit RGBA with premultiplied alpha. A color with
// premultiplied alpha goes through the matrix as it is; only its limit is the alpha.
static inline void ui_image_recolor(uint8_t *pixels, size_t count, const float m[9]) {
    for (size_t i = 0; i < count; i++, pixels += 4) {
        float r = pixels[0], g = pixels[1], b = pixels[2], a = pixels[3];
        for (int row = 0; row < 3; row++) {
            float v = m[row * 3] * r + m[row * 3 + 1] * g + m[row * 3 + 2] * b;
            pixels[row] = (uint8_t)((v < 0 ? 0 : v > a ? a : v) + 0.5f);
        }
    }
}
#endif
