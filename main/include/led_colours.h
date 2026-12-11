#ifndef LED_COLOURS_H
#define LED_COLOURS_H

#include "stdint.h"

typedef struct
{
    //[0-360]
    uint16_t hue;
    //[0-100]
    uint8_t saturation;
    //[0-100]
    uint8_t brightness;
} colour_hsv_t;

typedef struct
{
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} colour_rgb_t;

colour_rgb_t hsv2rgb(colour_hsv_t hsv);
colour_rgb_t normalize_colour(colour_hsv_t colour);

static const uint16_t HUE_RED = 0;
static const uint16_t HUE_ORANGE = 30;
static const uint16_t HUE_YELLOW = 60;
static const uint16_t HUE_LIME = 90;
static const uint16_t HUE_GREEN = 120;
static const uint16_t HUE_MINT = 150;
static const uint16_t HUE_CYAN = 180;
static const uint16_t HUE_AZURE = 210;
static const uint16_t HUE_BLUE = 240;
static const uint16_t HUE_PURPLE = 270;
static const uint16_t HUE_MAGENTA = 300;
static const uint16_t HUE_PINK = 330;

static const colour_rgb_t RGB_BLACK = (colour_rgb_t){
    .red = 0,
    .green = 0,
    .blue = 0,
};

#endif