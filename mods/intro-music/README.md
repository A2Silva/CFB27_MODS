# Intro Music

Plays your own song when the College Football 27 launch video starts. The song always starts from the beginning and fades out when
you press Start to enter the game. No song is included. Offline play only.

## Install
1. In Football Mod Manager, open **DLL mods**, add `intro-music-1.2.0.zip`, and enable it.
2. Put an `.mp3` in a folder named `IntroMusic` inside the game folder. The mod creates the folder if it isn't there.
3. Optional: add a picture named `loading-screen.png` (or `.jpg`) to the same folder to replace the first loading picture.
4. Launch from the Mod Manager.

With more than one song in the folder, it picks one at random each launch. Change volume and timing in `settings.ini`. If
something is wrong, `log.txt` says why.

## Notes
- Doesn't change any game files, so it shouldn't conflict with other mods.
- Works on its own. It pairs well with a launch video that has no sound; otherwise you hear both.
- Updating? Remove the old version from **DLL mods** first.
- It notices the video by watching for movement in the game window. Keep the game in front while it loads.
- Uses [miniaudio](https://miniaud.io) and [stb_image](https://github.com/nothings/stb) (both public domain / MIT-style).

## Build
`sh build.sh` with MinGW-w64 installed.
