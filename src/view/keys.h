/*
 * Maps raw key codes from the input layer to Lapsed actions.
 *
 * Per the CardputerZero key guide, F/Z/X/C act as Up/Left/Down/Right when not
 * typing, so users don't have to hold fn; real arrow keys work too.
 */

#pragma once

#include "lvgl.h"

#include <cstdint>

namespace view::keys {

enum class Action {
    None,
    Up,
    Down,
    Left,
    Right,
    Enter,
    Back,
    Soft1,  // key 4
    Soft2,  // key 5
    Soft3,  // key 6
    Soft4,  // key 7
    Soft5,  // key 8
};

inline Action classify(uint32_t key) {
    switch (key) {
        case LV_KEY_UP:
        case 'f':
        case 'F':
            return Action::Up;
        case LV_KEY_DOWN:
        case 'x':
        case 'X':
            return Action::Down;
        case LV_KEY_LEFT:
        case 'z':
        case 'Z':
            return Action::Left;
        case LV_KEY_RIGHT:
        case 'c':
        case 'C':
            return Action::Right;
        case LV_KEY_ENTER:
        case ' ':
            return Action::Enter;
        case LV_KEY_ESC:
        case LV_KEY_BACKSPACE:
            return Action::Back;
        case '4': return Action::Soft1;
        case '5': return Action::Soft2;
        case '6': return Action::Soft3;
        case '7': return Action::Soft4;
        case '8': return Action::Soft5;
        default:
            return Action::None;
    }
}

}  // namespace view::keys
