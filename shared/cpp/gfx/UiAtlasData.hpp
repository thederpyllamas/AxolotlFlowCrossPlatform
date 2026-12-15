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
    UI_FISH_BLUE = 28,
    UI_FISH_ORANGE = 29,
    UI_SEAWEED_GREEN = 30,
    UI_BUBBLE = 31,
    UI_WHITE_PIXEL = 32,
    UI_REGION_COUNT = 33
};

inline const UiRegionDef* getUiRegions() {
    static const UiRegionDef kRegions[UI_REGION_COUNT] = {
        {0.847656f, 0.242188f, 0.910156f, 0.367188f, 64.0f, 64.0f, 12.0f, 12.0f, 12.0f, 12.0f}, // button_square_idle
        {0.912109f, 0.242188f, 0.974609f, 0.367188f, 64.0f, 64.0f, 12.0f, 12.0f, 12.0f, 12.0f}, // button_square_hover
        {0.001953f, 0.386719f, 0.064453f, 0.511719f, 64.0f, 64.0f, 12.0f, 12.0f, 12.0f, 12.0f}, // button_square_clicked
        {0.089844f, 0.242188f, 0.277344f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // button_wide_idle
        {0.279297f, 0.242188f, 0.466797f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // button_wide_hover
        {0.468750f, 0.242188f, 0.656250f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // button_wide_clicked
        {0.279297f, 0.242188f, 0.466797f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // button_wider_idle
        {0.468750f, 0.242188f, 0.656250f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // button_wider_hover
        {0.089844f, 0.242188f, 0.277344f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // button_wider_clicked
        {0.847656f, 0.242188f, 0.910156f, 0.367188f, 64.0f, 64.0f, 12.0f, 12.0f, 12.0f, 12.0f}, // icon_panel_small
        {0.847656f, 0.242188f, 0.910156f, 0.367188f, 64.0f, 64.0f, 12.0f, 12.0f, 12.0f, 12.0f}, // icon_panel_big
        {0.658203f, 0.242188f, 0.845703f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // pop_up_window
        {0.089844f, 0.242188f, 0.277344f, 0.367188f, 192.0f, 64.0f, 16.0f, 16.0f, 12.0f, 12.0f}, // ribbon
        {0.324219f, 0.386719f, 0.402344f, 0.503906f, 80.0f, 60.0f, 22.0f, 22.0f, 18.0f, 18.0f}, // scrollbar_horizontal
        {0.835938f, 0.003906f, 0.894531f, 0.160156f, 60.0f, 80.0f, 18.0f, 18.0f, 22.0f, 22.0f}, // scrollbar_vertical
        {0.896484f, 0.003906f, 0.955078f, 0.160156f, 60.0f, 80.0f, 18.0f, 18.0f, 22.0f, 22.0f}, // scrollbar_slider
        {0.001953f, 0.242188f, 0.087891f, 0.382812f, 88.0f, 72.0f, 22.0f, 22.0f, 20.0f, 20.0f}, // toggle_box
        {0.001953f, 0.003906f, 0.119141f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_home
        {0.121094f, 0.003906f, 0.238281f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_play
        {0.240234f, 0.003906f, 0.357422f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_restart
        {0.359375f, 0.003906f, 0.476562f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_sound_on
        {0.478516f, 0.003906f, 0.595703f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_sound_off
        {0.597656f, 0.003906f, 0.714844f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_settings
        {0.533203f, 0.386719f, 0.552734f, 0.421875f, 20.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_tick
        {0.554688f, 0.386719f, 0.572266f, 0.421875f, 18.0f, 18.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_cross
        {0.716797f, 0.003906f, 0.833984f, 0.238281f, 120.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // icons_question
        {0.404297f, 0.386719f, 0.466797f, 0.503906f, 64.0f, 60.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // star_filled
        {0.468750f, 0.386719f, 0.531250f, 0.503906f, 64.0f, 60.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // star_empty
        {0.066406f, 0.386719f, 0.128906f, 0.511719f, 64.0f, 64.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // fish_blue
        {0.130859f, 0.386719f, 0.193359f, 0.511719f, 64.0f, 64.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // fish_orange
        {0.195312f, 0.386719f, 0.257812f, 0.511719f, 64.0f, 64.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // seaweed_green
        {0.259766f, 0.386719f, 0.322266f, 0.511719f, 64.0f, 64.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // bubble
        {0.575684f, 0.389648f, 0.576660f, 0.391602f, 4.0f, 4.0f, 0.0f, 0.0f, 0.0f, 0.0f}, // white_pixel
    };
    return kRegions;
}

}  // namespace axolotl
