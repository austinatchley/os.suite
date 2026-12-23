# Measurement kit

Finds out what a mix-bus plugin does, from the outside. You play one test file through it and analyse the result.

1. Write the test file (3 minutes, 48 kHz):
   ```bash
   python kit/kit.py make kit.wav
   ```
2. In your DAW, start a **48 kHz** session and put `kit.wav` on a track. Keep every fader at 0 dB and turn off
   anything else that changes the sound. Put the plugin on the track.
3. Turn the plugin's **limiter off**, and set its EQ, Input and Output to 0 dB. The limiter would hide the rest.
4. Export 32-bit float WAVs from the very start of the file: one each with Amount at 100, 0, 50 and 200 %.
5. Compare them, with our own engine next to them:
   ```bash
   engine/build/pbus_render kit.wav ours.wav limiter=0
   python kit/kit.py analyze kit.wav theirs_100.wav ours.wav
   ```

It reads the tone curve for centre and sides, the gain at 11 levels in each band, harmonics, attack and release,
the crossovers, and how the channels are linked.

- **Before starting a trial** of a plugin, practise with one you already own.
- **The release and attack readings are for comparing**, not the numbers on a plugin's dial. They also include
  about 15 to 30 ms at the start that the kit can't see into. Adjust our settings until both columns agree.
- **An external sidechain would be cleaner**: a loud signal drives the compressor while a quiet one shows what it
  does. The kit doesn't do that yet.
- `tests/test_kit.py` runs the kit on our own engine and checks that it finds the settings we chose.
