# Test checklist: intro-music v1.2.0

## Tested outside the game (Wine, 2026-12-26)
- [x] Plays an MP3 from 0:00 once the window appears
- [x] Ignores early presses, then fades out on the next press
- [x] Song names with spaces and non-English letters
- [x] No song, broken song, several songs
- [x] Does nothing inside other programs
- [x] Waits through a still picture with a moving loading circle, then starts with the video
- [x] Starts anyway if no video is noticed
- [x] Picture covers the first loading window and goes away with it
- [x] Skips silence at the start of a song file
- [x] Bad picture file is reported and skipped

## In the game (game 1.0.141.55564; ticked items confirmed with v1.0.0)
- [x] Loads from Football Mod Manager's DLL mods
- [x] Song is audible
- [x] Start time lines up with the video (v1.1.0)
- [x] Stops at the Start screen with a controller (PlayStation)
- [x] First loading picture is replaced (v1.1.0)
- [x] Song starts with no noticeable delay (v1.2.0)
- [ ] Offline dynasty loads and plays normally
