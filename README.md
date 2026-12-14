# Rotor Meadow

An offline side-scrolling shooter for FoloToy AI Passport. Skim the creek, dodge incoming fire in five lanes and take on three flying fortresses. Between stages, choose faster fire, a wingman or extra armor.

This branch builds **2.2.0 in English**, including the intro, menus, HUD, settings and serial diagnostics. The [Chinese build and detailed rendering notes](https://github.com/lewangdev/rotor-meadow/tree/a3602000c77a21b3d576c24f6eebbc1ee9f1164d) are available on the main line.

## Play

Turn the device sideways with the top edge on your right. Press OK to skip the 26-second intro. Choose **Launch** with Up or Down and press OK.

| Input | In flight |
| --- | --- |
| Up or Down | Switch lanes. Hold to keep moving. |
| OK | When the power bar is full, send out a pulse to clear shots and interrupt a beam warning. |
| Hold OK | Pause. Choose Resume, Settings or Main menu. |

The plane fires automatically. Dodge the red shots and move out of red warning lanes. Blue pickups refill power and green pickups repair armor. On the Motion edition, hold still for half a second at the main menu, then tilt to bank or pitch the plane. Both editions use buttons in combat.

In **Settings**, use Up or Down to choose volume, brightness or screen timeout. Press OK to edit, use Up or Down to adjust, then press OK to save. Hold OK to go back.

In **Flyover**, press OK to pause or resume. Up skips to the next shot. Down switches between normal and quarter speed or advances one frame when paused. Hold OK to exit.

## Build and check

Use ESP-IDF 5.5.3 for the ESP32-C3 with 8 MB of flash. The checked-in artwork and caption bitmaps are ready to build. With the ESP-IDF environment active, run the following commands from the project root.

```bash
./tools/validate.sh
./tools/check_render.sh
./tools/arcade.sh screens
```

Validation runs the host tests, builds and checks the merged image at `build/FoloToy-AI-Passport-full.bin` and archives matching debug files under `build/firmware/`. These commands leave the device untouched. Screen previews require FFmpeg. Use `./tools/arcade.sh intro` and `./tools/arcade.sh motion` for the intro and simulated tilt previews.

To change captions, edit `tools/type.py` and run `python3 tools/type.py`. The generator uses Pillow and the Medium and Heavy weights of Source Han Sans CN in `MEADOW_FONT_DIR`. It verifies glyph coverage and caption dimensions before writing `main/type.inc`.

## Rendering

The same C renderer drives host previews and the 320 × 240 RGB565 display. It projects 35 layers of aircraft sprites into a local depth buffer. Grass and water sample the same rotor wash field. A precomputed valley background keeps most of the menu static while the aircraft responds to motion.
