# express8c: FT8 decoder and encoder in C

express8c decodes 15-second FT8 recordings and makes FT8 test signals. The decoder
is a C port of the WSJT-X FT8 decoder. It runs on Linux and Windows and needs only
a C compiler to build. [OPTIMIZATIONS.md](OPTIMIZATIONS.md) explains how
it was made fast.

**This is the `esp32` branch, which is work in progress.** It makes the decoder small enough for microcontrollers with 8 MB
or more of external memory, such as the ESP32-S3 and the ESP32-P4. It finds the same messages as the
[main branch](https://github.com/Ulterior/express8c) in all 54 test recordings, at every depth and with `--extra-deep`.
So far it runs on a PC and in an emulator of the 32-bit RISC-V core that the ESP32-P4 has. The program for a
board, with the microphone, is still missing. On a PC, use the main branch: it is faster.

| Depth | Main branch: heap | This branch: heap | Fixed data | Stack | Instructions on a 32-bit RISC-V core |
|---|---|---|---|---|---|
| 1 | 10.9 MB | 3.1 MB | 0.5 MB | 74 KB | 2.0 billion |
| 2 | 14.1 MB | 3.9 MB | 0.5 MB | 84 KB | 3.5 billion |

The recording is `wavs/241002_075830.wav`, a busy one, with 1 thread. The average over the 54 recordings is 1.3 billion instructions
at depth 1 and 2.6 billion at depth 2. The emulated core finds the same 343 and 403 messages as a PC. [OPTIMIZATIONS.md](OPTIMIZATIONS.md#small-memory)
explains what was changed.

![Spectrogram of a recording with 22 decoded messages](docs/spectrogram.png)

This is what `./express8c_decode_c wavs/241002_075830.wav 2 --png=busy.png` draws, see
[Spectrogram](#spectrogram).

| Program | Does |
|---|---|
| `express8c_decode_c` | decodes a WAV file |
| `express8c_encode` | writes a WAV file with one or more FT8 messages |

**Contents:**
[Quick start](#quick-start) ·
[Build](#build) ·
[Decoder](#decoder) ·
[Spectrogram](#spectrogram) ·
[Encoder](#encoder) ·
[Use in another program](#use-in-another-program) ·
[Tests](#tests) ·
[Troubleshooting](#troubleshooting) ·
[License and credits](#license-and-credits)

## Quick start

```sh
sudo apt-get install gcc git
git clone -b esp32 https://github.com/Ulterior/express8c
cd express8c
./build_linux.sh
./express8c_decode_c wavs/240822_182015.wav 2
```

```
filename, index, message, sync, SNR, dr, freq, nap, qual
wavs/240822_182015.wav, 0, UA3LID RW3DW KO84, 85.9, 4, 0.5, 908.9, 0, 1.00
wavs/240822_182015.wav, 1, CQ G0FHM JO02, 26.4, 0, 0.5, 577.6, 0, 1.00
wavs/240822_182015.wav, 2, F5OYA/P RX3VF R-09, 22.4, -10, 1.1, 1031.2, 0, 0.92
...
elapsed 0.032 s wall, 0.055 s cpu (1.70x)
```

`2` is the depth, a good choice for most uses. Without it the decoder uses depth 1,
which is faster and finds less. To find the most, add [`--extra-deep`](#--extra-deep):

```sh
./express8c_decode_c wavs/240822_182015.wav 2 --extra-deep
```

## Build

### Linux

```sh
sudo apt-get install gcc git
git clone -b esp32 https://github.com/Ulterior/express8c
cd express8c
./build_linux.sh
```

The first build also fetches the FFT library, [PFFFT](https://github.com/marton78/pffft), into `third_party/`.

### Windows

Install [MSYS2](https://www.msys2.org), open its UCRT64 shell and run:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc git
git clone -b esp32 https://github.com/Ulterior/express8c
cd express8c
./build_windows.sh
```

In the MINGW64 shell the compiler is `mingw-w64-x86_64-gcc`. The `.exe` files are statically linked, so they need no
extra DLLs and can be copied to another PC. Visual Studio's compiler is not
supported. The top of `build_windows.sh` explains cross-compiling from Linux.

In tests under Wine the Windows decoder prints exactly what the Linux one prints. In the recordings that the encoder
makes, a few samples differ from Linux by 1, the smallest step.

On Windows, run the programs with backslashes in the paths, and set an environment
variable on a line of its own before the command:

| Shell | Example |
|---|---|
| Command Prompt | `set FT8_NTHREADS=1` |
| PowerShell | `$env:FT8_NTHREADS = 1` |

```
.\express8c_decode_c.exe wavs\240822_182015.wav 2
```

### Build settings

Set these in the environment of either build script.

| Variable | Default | Meaning |
|---|---|---|
| `FT8_THREADS` | 2 | Most threads the decoder can use, and how many it uses by default. `1` builds without threading. |
| `CC` | `gcc` | Compiler. When cross-compiling: `x86_64-w64-mingw32-gcc`. |
| `CFLAGS` | `-O3 -fomit-frame-pointer` | Optimisation flags |

```sh
FT8_THREADS=8 ./build_linux.sh
```

## Decoder

```
express8c_decode_c <wav> [depth] [hashtable_file] [--png[=FILE]] [--extra-deep]
```

| Argument | Default | Meaning |
|---|---|---|
| `<wav>` | required | Recording to decode, see [Input](#input) |
| `depth` | 1, or 2 with `--extra-deep` | 1, 2 or 3: how hard to search, see [Depth](#depth) |
| `hashtable_file` | none | Remembers callsigns between runs, see [Hashed callsigns](#hashed-callsigns) |
| `--png` | off | Draw a [spectrogram](#spectrogram) next to the WAV, with the extension `.png` |
| `--png=FILE` | off | Draw it to `FILE` |
| `--extra-deep` | off | Decode weaker signals; takes longer, see [below](#--extra-deep) |

The two `--` options can stand anywhere. The others go by position, so to give a
hash table file you must also give the depth.

Run the program without arguments to see its usage line. An unknown option, or a depth
other than 1, 2 or 3, is an error. If the name of a WAV file starts with `-`, write `./` in
front of it.

### Input

The WAV file must be:

- mono, 16-bit PCM
- 12000 samples per second
- one 15-second FT8 slot, starting on the slot boundary (seconds 0, 15, 30 or 45)

The decoder reads the first 15 seconds (180000 samples) and ignores the rest. A
shorter recording is filled up with silence. To convert another recording with SoX:

```sh
sox input.wav -r 12000 -c 1 -b 16 slot.wav
```

It searches 200 to 4000 Hz for the lowest tone of a signal.

### Depth

| Depth | How it works | Decodes in the 54 test recordings |
|---|---|---|
| 1 | One stage, basic error correction | 343 |
| 2 | Three stages, stronger error correction | 403 |
| 3 | As 2, but also tries weaker candidates and harder error correction | 415 |
| 2 `--extra-deep` | As 2, and follows the phase of the signals, see [below](#--extra-deep) | 444 |
| 3 `--extra-deep` | As 3, follows the phase too, and searches one more round | 448 |

After each pass the decoder subtracts the signals it found, so weaker ones
underneath can be decoded next.

Depth 3 finds more in total, but it can miss a signal in a particular recording that
depth 2 finds.

### `--extra-deep`

Decodes signals that are about 1 dB weaker, and many more next to strong ones, but takes
about twice as long. The normal soft decisions compare tones within groups of up to 3
symbols. With this option the decoder follows the phase and strength of a signal through
all 79 symbols. It also refines the timing of the signals that it subtracts, and at depth 3
it repeats the later stages once more, in another way, to find what is left.

Synthetic signals at depth 2, each decoded with and without the option:

| | Without | `--extra-deep` | Gain |
|---|---|---|---|
| Plain noise | 46.5% | 66.6% | +1.2 dB |
| Slow fading | 73.3% | 81.0% | +1.1 dB |
| Fast fading | 72.7% | 78.6% | +0.8 dB |
| Drift up to ±2 Hz | 58.9% | 69.3% | +0.8 dB |
| Noise pulses | 69.8% | 79.1% | +1.3 dB |
| Next to a strong signal | 65.2% | 79.2% | – |
| Busy band | 69.1% | 75.3% | – |

- In the 54 test recordings it finds 41 more messages at depth 2 and 33 more at depth 3, and loses
  none.
- It works at depth 2 and 3. If you give no depth, it uses depth 2.
- It can lose a signal that the normal decoder finds, but that is rare: of 37,244 synthetic signals
  it gained 4,085 and lost 36.
- False decodes in 2,550 synthetic recordings: 9 at depth 2 instead of 3, and 13 at depth 3
  instead of 9. In 6,000 recordings of noise alone there were none.
- `--refine-fix` of earlier versions still works by itself. It is the last part of
  `--extra-deep` at depth 3.

[OPTIMIZATIONS.md](OPTIMIZATIONS.md#extra-deep-decoding) has the method and all measurements.

### Output

Results go to standard output, one line per message, after a header line. The fields
are separated by a comma and a space.

| Column | Meaning |
|---|---|
| `filename` | WAV name as you gave it |
| `index` | Number of the message, from 0 |
| `message` | Decoded text |
| `sync` | Strength of the synchronisation tones relative to the noise |
| `SNR` | Signal-to-noise ratio in dB in 2500 Hz bandwidth, not below -24 |
| `dr` | Start time in seconds relative to the nominal start, which is 0.5 s into the slot |
| `freq` | Frequency of the lowest tone in Hz |
| `nap` | Type of a-priori information used; always 0 in this program |
| `qual` | Quality: near 1 is a clean decode, near 0 or negative is marginal and more likely false |

- Messages come in the order they were decoded, not sorted by frequency or strength.
- At most 128 messages are printed.
- The number of threads and the CPU type do not change the output.

The line `elapsed ... s wall, ... s cpu` goes to standard error, as do all error
messages. To keep only the results, redirect standard output:

```sh
./express8c_decode_c slot.wav 2 > decodes.csv
```

To show only the messages:

```sh
./express8c_decode_c slot.wav 2 2>/dev/null | awk -F', ' 'NR>1 {print $3}'
```

### Hashed callsigns

FT8 shortens some callsigns to a hash. The decoder can show such a callsign only if
it has heard it in full before:

- `<...>` is a hashed callsign that is not known
- `<IK8HEQ>` is a hashed callsign that was recognised

Each run starts with no known callsigns. To remember them, give a file name after the
depth and use the same file for each slot, in order of time:

```sh
for w in contwav/*.wav; do ./express8c_decode_c "$w" 2 calls.txt; done
```

In these 20 consecutive slots, two callsigns are then shown in full instead of as `<...>`.

- The file is created if it does not exist, and rewritten after every run.
- It keeps the 1000 most recent callsigns. Delete the file to start again.
- Do not let two runs use the same file at the same time; one would overwrite the
  other's callsigns.
- If the file cannot be written, the decoder warns you and still prints the messages.

It is a text file with one entry per line: hash size in bits (22, 12 or 10), hash,
callsign.

### Threads and CPU

| Variable | Meaning |
|---|---|
| `FT8_NTHREADS=N` | Use `N` threads, from 1 to the number built in (2). Other values are ignored. |

When you decode many files, it is more efficient to run several decoders at once with
one thread each:

```sh
ls wavs/*.wav | FT8_NTHREADS=1 xargs -P "$(nproc)" -I{} sh -c './express8c_decode_c "{}" 2 > "$(basename "{}" .wav).csv" 2>/dev/null'
```

### Exit codes

| Code | Meaning |
|---|---|
| 0 | Decoded, even if no message was found, or the spectrogram or callsign file could not be written |
| 1 | The WAV file cannot be opened or has the wrong format |
| 2 | No arguments, an unknown option or a wrong depth |

## Spectrogram

```sh
./express8c_decode_c wavs/241002_075830.wav 2 --png=busy.png
```

Frequency runs from left to right and time from top to bottom. Each decoded message
has a box around its signal and a label with its `index` and text. The white curve at the bottom
is the synchronisation strength at each frequency, and the dotted line is the
threshold for trying to decode. The default picture is 1280 pixels wide and covers 0
to 4000 Hz. An existing picture is overwritten.

These environment variables change it:

| Variable | Default | Meaning |
|---|---|---|
| `FT8_SPECTROGRAM` | | File name. Same as `--png=FILE`, and takes precedence over it. |
| `FT8_SPEC_FMIN`, `FT8_SPEC_FMAX` | 0, 4000 | Frequency range in Hz, up to 6000. One pixel is 3.125 Hz. |
| `FT8_SPEC_MIN`, `FT8_SPEC_MAX` | -8, 24 | Levels in dB, relative to the noise, of the darkest and brightest colour |
| `FT8_SPEC_ROWPX` | 2 | Height in pixels of each 0.04 s of time, 1 to 8 |
| `FT8_SPEC_FLATTIME` | 0 | `1` evens out level changes over time, such as AGC pumping and noise bursts |
| `FT8_SPEC_MARKS` | 1 | `0` hides boxes and labels |
| `FT8_SPEC_BOX` | 1 | `0` hides the boxes |
| `FT8_SPEC_LABELS` | 1 | `0` hides the labels |
| `FT8_SPEC_SYNC` | 1 | `0` hides the synchronisation curve |
| `FT8_SPEC_SYNCMAX` | 6.0 | Value at the top of the curve |
| `FT8_SPEC_SYNCH` | 90 | Height of the curve in pixels |
| `FT8_SPEC_RULER` | 1 | `0` hides the frequency scale |
| `FT8_SPEC_DEBUG` | | File for a table of levels: column, Hz, noise floor, mean, maximum |

```sh
FT8_SPEC_FMIN=500 FT8_SPEC_FMAX=1500 FT8_SPEC_ROWPX=3 ./express8c_decode_c wavs/241002_075830.wav 2 --png=part.png
```

## Encoder

`ft8` writes one message, and `multift8` writes many at different frequencies:

```
express8c_encode ft8      [options] <out.wav> <message>
express8c_encode multift8 [options] <out.wav> <messages.txt>
```

```sh
./express8c_encode ft8 -r 12000 -b 1500 one.wav "CQ G0ABC IO91"
./express8c_decode_c one.wav
```

| Option | Default | Used by | Meaning |
|---|---|---|---|
| `-r`, `--sample-rate N` | 48000 | both | 12000 or 48000. **The decoder needs 12000.** |
| `-b`, `--baseband F` | 1500 (`ft8`), 235 (`multift8`) | both | Frequency of the lowest tone in Hz, at least 51. For `multift8`, that of the first message. |
| `--speedup N` | 1 | `ft8` | Play `N` times faster. The samples stay the same; the file gets `N` times the sample rate. |
| `-c`, `--single-channel` | off | `multift8` | Mix all messages into one channel. **The decoder needs this.** Without it, each message has its own channel. |
| `--spacing N` | 55 | `multift8` | Distance between messages in Hz. An FT8 signal is 50 Hz wide. |
| `-v`, `--verbose` | off | both | Report progress on standard error |
| `--help` | | both | Show the options |

Write an option and its value as two words: `--spacing 60`, not `--spacing=60`. Short
options cannot be combined.

### Messages

- Put the message in quotes. Without them, a report such as `-05` is taken as an option.
- Lower case is converted to upper case.
- FT8 has fixed message forms, such as `CQ G0ABC IO91`, `K1ABC W9XYZ -05` and
  `K1ABC W9XYZ RR73`. Any other text can have at most 13 characters: `TNX BOB 73 GL`.
- If FT8 cannot send the message exactly, no file is written, and the program shows what
  would have been sent.

### Many messages

`multift8` reads one message per line, at most 37 characters each and at most 254
messages. Empty lines are skipped. `-` reads them from standard input:

```sh
printf '%s\n' "CQ G0ABC IO91" "K1ABC W9XYZ -05" | ./express8c_encode multift8 -c -r 12000 -b 1000 --spacing 100 many.wav -
./express8c_decode_c many.wav 2
```

This puts the messages at 1000 and 1100 Hz.

### Output file

- 16-bit PCM, 12.64 seconds long, without noise.
- The signal starts at the first sample, so the decoder shows a `dr` of -0.5. To transmit
  it, start playing 0.5 s after the slot boundary.
- An existing file is never overwritten. Delete it first.
- `-` as the file name writes the WAV to standard output:

  ```sh
  ./express8c_encode ft8 -r 48000 - "CQ G0ABC IO91" | aplay
  ```

  On Windows, do this in the Command Prompt. PowerShell before version 7.4 damages binary
  data sent through `|` or `>`.

### Exit codes

| Code | Meaning |
|---|---|
| 0 | File written, or help shown |
| 1 | Wrong option or value, or the output file already exists |
| 2 | No arguments, or neither `ft8` nor `multift8` |
| 51 | The message cannot be sent as FT8 |
| 60 | The output file cannot be written |
| 70 | The message file cannot be read |
| 100 | Making the signal failed |
| 255 | The message file has no messages, or more than 254 |

## Use in another program

Run a build script once, which fetches PFFFT. Then compile `csrc/*.c`, `decode_ft8.c` and two files of PFFFT into your
program, with the options below.

This complete program decodes a 12 kHz mono WAV file with a plain 44-byte header:

```c
#include <stdio.h>
#include <stdlib.h>
#include "decode_ft8.h"
#include "csrc/pool.h"

/* samples: 180000 values (15 s at 12000 Hz, mono); zeros where there is no audio */
int decode_slot(void *ctx, int16_t *samples) {
    static decodeResult found[200];
    decodeArray out = {0, 200, found};
    decodeParamsFT8 p;

    decode_context_set_for_thread(ctx);
    set_default_decode_ft8_params(&p);
    p.audio_samples = samples;
    p.ndepth = 2;                      /* 1, 2 or 3 */
    p.nfa = 200; p.nfb = 4000;         /* band to search, Hz */
    p.extra_deep = false;              /* true: as --extra-deep */
    if (decode_ft8(&p, &out) != 0) return -1;
    for (size_t i = 0; i < out.cnt; i++)
        printf("%4d dB %5.1f s %6.1f Hz  %s\n", found[i].snr, found[i].dr, found[i].freq, found[i].decoded);
    return (int)out.cnt;
}

int main(int argc, char **argv) {
    static int16_t samples[180000];
    void *ctx = NULL; float unused = 0.0f;
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");    /* a 16-bit mono 12 kHz WAV with a plain 44-byte header */
    if (!f) return 1;
    fseek(f, 44, SEEK_SET);
    size_t n = fread(samples, 2, 180000, f); fclose(f); (void)n;

    new_decode_context(&ctx, &unused); /* keep it between recordings: it remembers callsigns */
    decode_slot(ctx, samples);
    destroy_decode_context(&ctx);
    ft8_pool_stop();
    return 0;
}
```

```sh
P=third_party/pffft
gcc -O3 -std=gnu17 -ffp-contract=off -Wno-psabi -DFT8_THREADS=2 -DPFFFT_SIMD_DISABLE -DPFFFT_COMMON_NO_DOUBLE -DPFFFT_STATIC_DEFINE \
    -I. -Icsrc -I$P/include/pffft example.c decode_ft8.c csrc/*.c $P/src/pffft.c $P/src/pffft_common.c -o example -lm -lpthread
```

`decodeParamsFT8` has these settings:

| Field | Default | Meaning |
|---|---|---|
| `audio_samples` | none | 180000 samples, always read in full |
| `ndepth` | 1 | Depth, 1 to 3 |
| `nfa`, `nfb` | 200, 4007 | Band to search in Hz, limited to 100 to 4910 |
| `nfqso` | 1500 | Candidates within 10 Hz of this frequency are tried first |
| `extra_deep` | false | As `--extra-deep`; needs depth 2 or 3 |
| `apriori` | false | Use known callsigns to decode weaker signals, see [below](#known-callsigns) |
| `myCall`, `hisCall` | `K1ABC`, `W9XYZ` | Callsigns for `apriori`, in capital letters |
| `nqsoprogress` | 0 | How far the contact has got, 0 to 5, for `apriori` |

- `out.len` is the room in the array. The decoder finds at most 200 messages.
- A context remembers callsigns, so keep it for consecutive slots. `import_hash_table()` and
  `export_hash_table()` load and save them; `decode_main.c` shows how.
- Several threads can decode at once if each has its own context and has called
  `decode_context_set_for_thread()`. One decode at a time uses the worker threads; others
  run on their own thread.
- `ft8_pool_stop()` ends the worker threads. The next decode starts them again.

### Known callsigns

When you wait for an answer, most of the next message is known already. With `apriori` the
decoder uses that to find weaker signals near `nfqso`:

```c
p.apriori = true;
strcpy(p.myCall, "LY1H");   p.myCallLen = 4;
strcpy(p.hisCall, "K1ABC"); p.hisCallLen = 5;
p.nfqso = 1210;                    /* where the other station is, Hz */
p.nqsoprogress = 3;                /* you have sent R and a report */
```

| Decoded of 240 signals at -22.5 dB, depth 2 | Without | `apriori` |
|---|---|---|
| Normal | 5 | 138 |
| `extra_deep` | 94 | 215 |

In 1,500 recordings of noise alone it decoded nothing. It takes about 20% longer. Versions before 1.1.1
skipped many of these signals: they found 97 and 94.

## Tests

The scripts run on Linux and need bash. Run them from this folder after building.

| Command | Does |
|---|---|
| `./regress.sh` | Compares the 54 recordings with the reference results at depth 2 |
| `./regress3.sh` | The same at depth 3 |

`BIN=./other_build` in front of a script tests another decoder.

The depth 2 references come from the original express8 decoder. Every message, SNR, time
and frequency matches them. The sync strength or
quality differs slightly in 15 of the 54 recordings at depth 2, and in 14 at depth 3 (against
its own reference); `regress.sh` lists them and still passes.

| Folder | Holds |
|---|---|
| `wavs/` | 34 separate recordings |
| `contwav/` | 20 consecutive slots |
| `goldens/`, `goldens3/` | Reference results at depth 2 and 3 |
| `csrc/` | The decoder |

`ft8_constants.h` holds all constants: protocol values, decoder settings, limits, message
fields, option names, exit codes and the settings of the spectrogram.

## Troubleshooting

| You see | Do this |
|---|---|
| `expected 12000 Hz, got 48000` | Convert the recording ([Input](#input)). For a file from the encoder, use `-r 12000`. |
| `need mono 16-bit PCM` | Convert the recording. For `multift8`, use `-c`. |
| `not a WAV file` | The file is in another format, such as MP3 or FLAC. Convert it. |
| No messages, no error | Check that the recording starts on the slot boundary. Look at the signals with `--png`, and try depth 2 or 3, or `--extra-deep`. |
| `<...>` in messages | Use a [hash table file](#hashed-callsigns). |
| `file ... already exists, not overwriting` | Delete the file or choose another name. |
| `unknown option`, `could not match option` | Check the option's spelling, and put the message in quotes. |
| `cannot encode message` | Shorten the message or use a standard form ([Messages](#messages)). |
| `cannot fetch PFFFT` | The first build needs git and an internet connection ([Build](#build)). |

## License and credits

Copyright (C) 2026 Leo, LY1H

express8c is free software under the [GNU General Public License, version 3](LICENSE). It
comes without any warranty.

It is a modified version of express8, an open-source FT8 encoder/decoder by Eric Urban
(`hydrogen18`), hosted on
[hydrogen18/express8 on Codeberg](https://codeberg.org/hydrogen18/express8). express8 wraps
heavily modified source code from [WSJT-X](https://wsjt.sourceforge.io) 2.6.1 in a C layer.

> The algorithms, source code, look-and-feel of WSJT-X and related programs, and protocol
> specifications for the modes FSK441, FST4, FT8, JT4, JT6M, JT9, JT65, JTMS, QRA64, Q65,
> MSK144 are Copyright (C) 2001-2023 by one or more of the following authors: Joseph
> Taylor, K1JT; Bill Somerville, G4WJS; Steven Franke, K9AN; Nico Palermo, IV3NWV; Greg
> Beam, KI7MT; Michael Black, W9MDB; Edson Pereira, PY2SDR; Philip Karn, KA9Q; and other
> members of the WSJT Development Group.

If you share a copy or your own version, keep these credits and links, publish it under the
same license with its source code, and say clearly that you changed it. [NOTICE](NOTICE)
has the exact terms.
