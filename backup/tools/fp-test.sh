#!/bin/sh
# Starts the build's game silently in the background (windowed, muted, last save, no episodes, first person on).
S=/private/tmp/claude-501/-Users-akshmnd--t3-scratch-2026-11-30-hey-so-i-need-your-8236e89c/e72a6a29-ac81-4885-9737-07b17cf5c009/scratchpad
cd /tmp && env GTAIV_GFX=metal GTAIV_FULLSCREEN=window GTAIV_RUN_IN_BACKGROUND=1 GTAIV_CONTINUE=1 GTAIV_SKIP_INTRO=1 GTAIV_FAST_LOADING=1 GTAIV_MODS=1 GTAIV_FF_BUNDLE=1 RECOMP_UPSCALER=taa RECOMP_AUDIO_MUTE=1 GTAIV_SPATIAL_AUDIO=0 SDL_AUDIO_DRIVER=dummy GTAIV_FIRST_PERSON=1 GTAIV_FIRST_PERSON_START=1 "$@" GTAIV_LOG=$S/fp-test.log nohup "/Applications/Liberty Pro Max.app/Contents/MacOS/gtaiv" --no-launcher --game-dir "$HOME/Games/GTAIV-CE/GTAIV" > $S/fp-stdout.log 2>&1 &
