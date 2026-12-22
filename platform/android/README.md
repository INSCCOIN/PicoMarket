# PicoMarket for Android

The Web/Windows version of the game in a native app. Targets Android 17
(API 37), runs on Android 11 and up. No permissions, no network, no libraries.

## Build

- **On GitHub:** push this branch as `Android`. `.github/workflows/android.yml`
  builds it; the APK is under Actions > the run > Artifacts.
- **Android Studio:** open `platform/android`, let it sync, press Run.
- **Command line:** `./gradlew assembleRelease` in this folder (JDK 17 and the
  Android SDK), then `app/build/outputs/apk/release/app-release.apk`.

`test.keystore` signs every build with the same key, so updates install over
each other and keep your saves. It is public: make a private key before
publishing on Google Play.

## Touch

| Gesture | What it does |
|---|---|
| Tap | Presses the nearest button, or selects a row |
| Double tap | Opens the row (OK does too) |
| Drag, flick | Scrolls a list |
| Drag on the big chart | Moves the day cursor |
| Pinch on the big chart | Zooms |
| Back | Esc; leaves the app from the title screen |

The buttons are the tabs (tap again for the next sub-page), the keys the open
screen offers, the arrows, and the clock. **Abc** opens the keyboard, **Files**
backs up or imports saves. Hardware keyboards and mice work.

## How it fits together

- `src/` is shared with every other version. `PM_TOUCH` picks the phone wording;
  the `ui_touch_*` functions at the end of `ui.c` serve the touch layer.
- `platform/windows/view.c` scales the picture. Upright phones get about 60
  columns by 46 rows; `TALL` in `gfx.h` marks those layouts.
- `cpp/touch.c` turns fingers into clicks and scrolling. `cpp/main.c` is the
  screen, sound and saves. Both run on the one thread in `Game.java`.
- Leaving the app saves the game to the autosave slot and stops the clock.
