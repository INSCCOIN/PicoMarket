package com.insccoin.picomarket;

import android.view.KeyEvent;

/** The game's key codes (src/platform.h). */
final class Keys {
    static final int BS = 0x08, TAB = 0x09, ENTER = 0x0A, ESC = 0xB1, LEFT = 0xB4, UP = 0xB5, DOWN = 0xB6,
            RIGHT = 0xB7, DEL = 0xD4, HOME = 0xD2, END = 0xD5, PGUP = 0xD6, PGDN = 0xD7,
            F1 = 0x81, F2 = 0x82, F5 = 0x85, F10 = 0x90, F12 = 0x8C;

    private Keys() {}

    /** A hardware key, or -1 for one the game has no use for. */
    static int from(int code, KeyEvent e) {
        switch (code) {
            case KeyEvent.KEYCODE_DPAD_UP: return UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return DOWN;
            case KeyEvent.KEYCODE_DPAD_LEFT: return LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return RIGHT;
            case KeyEvent.KEYCODE_DPAD_CENTER:
            case KeyEvent.KEYCODE_NUMPAD_ENTER:
            case KeyEvent.KEYCODE_ENTER: return ENTER;
            case KeyEvent.KEYCODE_DEL: return BS;
            case KeyEvent.KEYCODE_FORWARD_DEL: return DEL;
            case KeyEvent.KEYCODE_ESCAPE: return ESC;
            case KeyEvent.KEYCODE_TAB: return TAB;
            case KeyEvent.KEYCODE_MOVE_HOME: return HOME;
            case KeyEvent.KEYCODE_MOVE_END: return END;
            case KeyEvent.KEYCODE_PAGE_UP: return PGUP;
            case KeyEvent.KEYCODE_PAGE_DOWN: return PGDN;
            case KeyEvent.KEYCODE_F10: return F10;
            case KeyEvent.KEYCODE_F12: return F12;
            default: break;
        }
        if (code >= KeyEvent.KEYCODE_F1 && code <= KeyEvent.KEYCODE_F9) return F1 + code - KeyEvent.KEYCODE_F1;
        if (e.isCtrlPressed() || e.isMetaPressed()) return -1;
        int c = e.getUnicodeChar();
        return c >= 32 && c < 127 ? c : -1;
    }
}
