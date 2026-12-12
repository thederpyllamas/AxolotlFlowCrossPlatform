#pragma once

namespace axolotl {

struct UiRegionDef {
    float u0, v0, u1, v1;
    float w, h;
    float padL, padR, padT, padB;
};

enum UiRegionId {
    UI_BUTTON_SQUARE_IDLE = 0,
    UI_BUTTON_SQUARE_HOVER = 1,
    UI_BUTTON_SQUARE_CLICKED = 2,
    UI_BUTTON_WIDE_IDLE = 3,
    UI_BUTTON_WIDE_HOVER = 4,
    UI_BUTTON_WIDE_CLICKED = 5,
    UI_BUTTON_WIDER_IDLE = 6,
    UI_BUTTON_WIDER_HOVER = 7,
    UI_BUTTON_WIDER_CLICKED = 8,
    UI_ICON_PANEL_SMALL = 9,
    UI_ICON_PANEL_BIG = 10,
    UI_POP_UP_WINDOW = 11,
    UI_RIBBON = 12,
    UI_SCROLLBAR_HORIZONTAL = 13,
    UI_SCROLLBAR_VERTICAL = 14,
    UI_SCROLLBAR_SLIDER = 15,
    UI_TOGGLE_BOX = 16,
    UI_ICONS_HOME = 17,
    UI_ICONS_PLAY = 18,
    UI_ICONS_RESTART = 19,
    UI_ICONS_SOUND_ON = 20,
    UI_ICONS_SOUND_OFF = 21,
    UI_ICONS_SETTINGS = 22,
    UI_ICONS_TICK = 23,
    UI_ICONS_CROSS = 24,
    UI_ICONS_QUESTION = 25,
    UI_STAR_FILLED = 26,
    UI_STAR_EMPTY = 27,
    UI_WHITE_PIXEL = 28,
    UI_REGION_COUNT = 29
};

inline const UiRegionDef* getUiRegions() {
    static const UiRegionDef kRegions[UI_REGION_COUNT] = {
        {0.576172f, 0.597656f, 0.654297f, 0.753906f, 80.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_square_idle
        {0.656250f, 0.597656f, 0.734375f, 0.753906f, 80.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_square_hover
        {0.736328f, 0.597656f, 0.814453f, 0.753906f, 80.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_square_clicked
        {0.001953f, 0.597656f, 0.095703f, 0.753906f, 96.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_wide_idle
        {0.097656f, 0.597656f, 0.191406f, 0.753906f, 96.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_wide_hover
        {0.193359f, 0.597656f, 0.287109f, 0.753906f, 96.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_wide_clicked
        {0.289062f, 0.597656f, 0.382812f, 0.753906f, 96.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_wider_idle
        {0.384766f, 0.597656f, 0.478516f, 0.753906f, 96.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_wider_hover
        {0.480469f, 0.597656f, 0.574219f, 0.753906f, 96.0f, 80.0f, 24.0f, 24.0f, 24.0f, 24.0f}, // button_wider_clicked
        {0.816406f, 0.597656f, 0.894531f, 0.753906f, 80.0f, 80.0f, 24.0f, 24.0f, 18.0f, 18.0f}, // icon_panel_small
        {0.818359f, 0.359375f, 0.912109f, 0.546875f, 96.0f, 96.0f, 26.0f, 26.0f, 20.0f, 20.0f}, // icon_panel_big
        {0.357422f, 0.003906f, 0.482422f, 0.253906f, 128.0f, 128.0f, 28.0f, 28.0f, 28.0f, 28.0f}, // pop_up_window
        {0.597656f, 0.359375f, 0.816406f, 0.578125f, 224.0f, 112.0f, 96.0f, 96.0f, 24.0f, 52.0f}, // ribbon
        {0.150391f, 0.757812f, 0.228516f, 0.875000f, 80.0f, 60.0f, 22.0f, 22.0f, 18.0f, 18.0f}, // scrollbar_horizontal
        {0.896484f, 0.597656f, 0.955078f, 0.753906f, 60.0f, 80.0f, 18.0f, 18.0f, 22.0f, 22.0f}, // scrollbar_vertical
        {0.001953f, 0.757812f, 0.060547f, 0.914062f, 60.0f, 80.0f, 18.0f, 18.0f, 22.0f, 22.0f}, // scrollbar_slider
        {0.062500f, 0.757812f, 0.148438f, 0.898438f, 88.0f, 72.0f, 22.0f, 22.0f, 20.0f, 20.0f}, // toggle_box
        {0.484375f, 0.003906f, 0.601562f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_home
        {0.603516f, 0.003906f, 0.720703f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_play
        {0.722656f, 0.003906f, 0.839844f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_restart
        {0.841797f, 0.003906f, 0.958984f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_sound_on
        {0.001953f, 0.359375f, 0.119141f, 0.593750f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_sound_off
        {0.121094f, 0.359375f, 0.238281f, 0.593750f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_settings
        {0.240234f, 0.359375f, 0.357422f, 0.593750f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_tick
        {0.359375f, 0.359375f, 0.476562f, 0.593750f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_cross
        {0.478516f, 0.359375f, 0.595703f, 0.593750f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_question
        {0.001953f, 0.003906f, 0.177734f, 0.355469f, 180.0f, 180.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // star_filled
        {0.179688f, 0.003906f, 0.355469f, 0.355469f, 180.0f, 180.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // star_empty
        {0.231934f, 0.760742f, 0.232910f, 0.762695f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // white_pixel
    };
    return kRegions;
}

}  // namespace axolotl
