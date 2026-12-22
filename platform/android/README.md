# PicoMarket for Android

A native touch app around the game's market engine. Targets Android 17
(API 37), runs on Android 11 and up. No permissions, no network, no libraries.

## Build

- **On GitHub:** push the `Android` branch. `.github/workflows/android.yml`
  builds the APK (Actions > the run > Artifacts), then boots an emulator and
  taps through every screen (`test/tour.py`); its screenshots are kept too.
- **Android Studio:** open `platform/android`, let it sync, press Run.
- **Command line:** `./gradlew assembleRelease` (JDK 17 and the Android SDK).

`test.keystore` signs every build with the same key, so updates install over
each other and keep your saves. It is public: make a private key before
publishing on Google Play.

## How it fits together

- `src/` is the shared game. The app never draws its handheld screens; small
  `PM_NATIVE` hooks expose the settings, scenario editor and sandbox lists.
- `cpp/api.c` is the whole game without a screen: questions such as
  `market 0 1 0` or `asset 5` answer in JSON, commands such as `order ...` act.
  `cpp/main.c` adds time, sound and save files.
- `Game.java` runs all of that on one thread and tells the screen when the
  world moved, about four times a second.
- `N.java` describes a piece of screen; it changes only the views that differ,
  so scrolling and dragging go on undisturbed. `Page.java` is a screen: what it
  asks, how it draws. `Ui.java` has the shared parts, `Charts.java` the charts.
- Leaving the app saves to the autosave slot and stops the clock.
