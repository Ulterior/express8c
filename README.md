# express8c: FT8 decoder and encoder in C

express8c decodes 15-second FT8 recordings and makes FT8 test signals. The decoder
is a C port of the WSJT-X FT8 decoder. It runs on Linux, Windows and the Raspberry Pi and needs only
FFTW (single precision) to build. [OPTIMIZATIONS.md](OPTIMIZATIONS.md) explains how
it was made fast.

**Decodes signals down to about -23 dB SNR, up to about 1.8 dB weaker than the standard WSJT-X decoder does.** See
[Sensitivity](#sensitivity).

**New in 1.4: [`--extra-deep`](#--extra-deep) finds more, again without losing anything.** It copes better with other stations in the
way, and finds stations almost on top of a stronger one. A `*` marks what only it finds. `--cty.dat` adds the
[country of the caller](#country-of-the-caller), and `--json` prints the messages as [JSON](#json).
1.4.1 shows fewer [false free texts](OPTIMIZATIONS.md#false-free-texts) such as `4B+HUILPVLMHG`, and tries a little more with `--extra-deep`.
1.4.2 no longer shows `<K1ABC>` or `<W9XYZ>` by mistake for a [hashed callsign](#hashed-callsigns) that is not known.
1.4.3 shows fewer [false messages with `/P`, `/R` or `R`](OPTIMIZATIONS.md#false-messages-with-p-r-or-r), and a message only once if its hashed callsign
becomes known within the slot. [`kiwi-sdr-skimmer`](#live-from-a-kiwisdr) takes bands such as `20m`, and leaves a receiver that brings no messages.
1.4.4 shows even fewer false messages, now also [contest messages, free texts and long callsigns](OPTIMIZATIONS.md#more-kinds-of-false-messages),
and at depth 3 `--extra-deep` no longer misses the few messages that only depth 3 found. For that it takes 12% longer.
1.4.5 corrects an error of 1.4.4, which could drop callsigns such as `EK/RX3DPK` or `HC1MD/2`, and `kiwi-sdr-skimmer` can write a
[detailed log](#live-from-a-kiwisdr) with `--output`.
1.4.6 finds the same and is faster: about 10% at depth 3 and 7 to 9% with `--extra-deep`, on busy bands up to 14%.
[How](OPTIMIZATIONS.md#a-shorter-way-to-refine-the-time)
1.4.7 is faster on the [Raspberry Pi](#raspberry-pi): its Fourier transforms take [about a third less time](OPTIMIZATIONS.md#stored-fft-plans).
On a PC nothing changes.
1.4.8 made `--extra-deep` faster, but lost 7 of about 51,000 messages in 1,139 busy slots. 1.4.9 decodes as 1.4.7 does, so they are back.

**New in 1.5: `--extra-deep` is faster**, 8% in busy slots on a PC and more on a [Raspberry Pi](#raspberry-pi). It
[gives up early](OPTIMIZATIONS.md#giving-up-early) on candidates that cannot be decoded, as 1.4.8 did, but more carefully: in the same 1,139
slots it finds as many messages as 1.4.9.

**New in 1.6: `--extra-deep` finds 2% more in busy slots.** It takes [stations that overlap](OPTIMIZATIONS.md#overlapping-stations-together-version-16) out
of the recording together, which uncovers weaker ones below them. In the same 1,139 slots it finds 1,163 messages more than 1.5.0 and misses 6. It
takes about 10% longer there. Without the option nothing changes.

**New in 1.8: `--extra-deep` finds 12% more.** Short, strong bursts from other stations no longer hide a signal, and signals at the edges of a receiver's filter are found, too. In 2,693
slots from KiwiSDR receivers that is 132,457 messages instead of 118,155, for 30 to 45% more time. [How it works](OPTIMIZATIONS.md#everything-equally-strong-version-18)

**New in 1.7.1: more expected messages, 15.9% instead of 14.9% on top.** When a station has just called `CQ` or ended a contact, `kiwi-sdr-skimmer` now also looks for
the stations that may [call it](#expected-messages). The mark of these confirmed predictions is now `^` instead of `+`, which looked like a part of the report. `*` still
marks what only the deep search found.

**New in 1.7: `kiwi-sdr-skimmer` finds 14.9% more with `--extra-deep`.** It remembers what the last slots have brought and looks for
[messages that are expected](#expected-messages), such as the next `CQ` of a station that has faded, or its `73`. Single recordings
decode as before. Messages with `CQ`, `DE` or `QRZ` where the sender should be, which were always false, are no longer shown, and callsigns such as `W1MA/1MA`
get their country.

**New in 1.3: more signals at depth 2 and 3, and nothing gets lost.** A signal that does not decode gets a
[second try](OPTIMIZATIONS.md#keep-everything-and-a-second-try), a little beside its best time and frequency. Depth 3 and
[`--extra-deep`](#--extra-deep) now keep every message that depth 2 finds. Version 1.2.1 found more because it no longer
[misses strong signals](#why-strong-signals-were-missed).

| Messages in the 54 test recordings | 1.2.0 | 1.2.1 | 1.3.0 | 1.4.0 | 1.4.1 | 1.4.2 | 1.4.3 | 1.4.4 | 1.4.5 | 1.4.6 | 1.4.7 | 1.4.8 | 1.4.9 | 1.5.0 | 1.6.0 | 1.7.0 | 1.7.1 | 1.8.0 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Depth 1 | 343 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 |
| Depth 2 | 403 | 417 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 |
| Depth 3 | 415 | 429 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 |
| Depth 2, `--extra-deep` | 444 | 458 | 481 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 491 | 491 | 491 | 535 |
| Depth 3, `--extra-deep` | 448 | 464 | 494 | 500 | 501 | 501 | 501 | 502 | 502 | 502 | 502 | 502 | 502 | 502 | 503 | 503 | 503 | 541 |

**New in 1.2: [`kiwi-sdr-skimmer`](#live-from-a-kiwisdr)** decodes FT8 live from a KiwiSDR receiver on the internet and
prints the messages in the terminal. It needs no radio and no sound card.

**New in 1.1: [`--extra-deep`](#--extra-deep)** decodes signals that are about 1 dB weaker, and many
more next to strong ones. Since 1.1.1, [known callsigns](#known-callsigns) help with many more signals in the library.
1.1.3 finds the same as 1.1.2 and is 9 to 17% faster. 1.1.4 adds ready-made programs for the
[Raspberry Pi](#raspberry-pi).

### Sensitivity

The signal-to-noise ratio at which half of the signals decode, in plain noise. It is measured in 2500 Hz, as usual for FT8:

| Decoder | Half decode at |
|---|---|
| The method of WSJT-X, depth 2 (express8c 1.2.1) | -20.8 dB |
| The method of WSJT-X, depth 3 (express8c 1.2.1) | -20.9 dB |
| Depth 2 | -21.2 dB |
| Depth 3 | -21.4 dB |
| Depth 2, `--extra-deep` | -22.6 dB |
| Depth 3, `--extra-deep` | **-22.7 dB** |

These are 1,800 synthetic signals for each decibel, without [known callsigns](#known-callsigns), which help further. WSJT-X
itself was not run: the first two rows are its decoder as ported to C here. The improvements of WSJT-X 3.0.2 add about 0.2 dB
to them. With fading the gain is smaller, 1.1 to 1.4 dB.

### Why strong signals were missed

It was a real bug, and WSJT-X's own code has it too. The search scores each frequency for signals starting near the normal
time, then checks only the best 1,000. The normal band has 1,217. A strong signal starting more than 0.4 s off scores very
badly there, so it could be among the 217 never checked. Since version 1.2.1 all of them are checked.
That found 10 to 16 more messages in the 54 test recordings and lost none. [More about it](OPTIMIZATIONS.md#strong-signals-that-were-missed)

### Example and speed

![Spectrogram of a recording with 25 decoded messages](docs/spectrogram.png)

This is what `./express8c_decode_c wavs/241002_075830.wav 2 --png=busy.png` draws, see
[Spectrogram](#spectrogram).

**Decoding speed comparison** on 2 cores of an Intel Xeon server (virtual machine, 8 GB of memory, Linux x64):

| Project | Depth 1 ST | Depth 2 ST | Depth 3 ST | Depth 1 MT4 | Depth 2 MT4 | Depth 3 MT4 |
|---|---|---|---|---|---|---|
| [express8c](https://github.com/Ulterior/express8c) (C) | 15 ms | 34 ms | 75 ms | 9 ms | 20 ms | 44 ms |
| [express8js](https://github.com/Ulterior/express8js) (JavaScript, Node.js 22) | 114 ms | 240 ms | 504 ms | 94 ms | 214 ms | 402 ms |
| [express8net](https://github.com/Ulterior/express8net) (C#, .NET 10) | 45 ms | 96 ms | 175 ms | 25 ms | 54 ms | 99 ms |
| [express8java](https://github.com/Ulterior/express8java) (Java 25, vector instructions) | 35 ms | 79 ms | 153 ms | 19 ms | 45 ms | 93 ms |
| [express8rust](https://github.com/Ulterior/express8rust) (Rust) | 19 ms | 43 ms | 91 ms | 11 ms | 26 ms | 53 ms |

ST is 1 thread and MT4 is 4 threads, which share the 2 cores here. The times are averages per 15-second recording over the
54 test recordings, for the decoding alone, once the program has warmed up. In express8js, 4 workers
help the main thread.

All find the same messages: 430 at depth 2 and 447 at depth 3.

With `--extra-deep` all of them find 491 at depth 2 and 503 at depth 3 since version 1.6.0:

| Project | Depth 2 ST | Depth 3 ST | Depth 2 MT4 | Depth 3 MT4 |
|---|---|---|---|---|
| [express8c](https://github.com/Ulterior/express8c) (C) | 126 ms | 207 ms | 74 ms | 117 ms |
| [express8js](https://github.com/Ulterior/express8js) (JavaScript, Node.js 22) | 820 ms | 1255 ms | 640 ms | 915 ms |
| [express8net](https://github.com/Ulterior/express8net) (C#, .NET 10) | 284 ms | 423 ms | 160 ms | 232 ms |
| [express8java](https://github.com/Ulterior/express8java) (Java 25, vector instructions) | 264 ms | 403 ms | 151 ms | 235 ms |
| [express8rust](https://github.com/Ulterior/express8rust) (Rust) | 160 ms | 254 ms | 94 ms | 146 ms |

Version 1.8.0 of express8c finds 535 and 541, in 188 ms and 276 ms with 1 thread, and 111 ms and 160 ms with 4.

| Program | Does |
|---|---|
| `express8c_decode_c` | decodes a WAV file |
| `express8c_encode` | writes a WAV file with one or more FT8 messages |
| `kiwi-sdr-skimmer` | decodes live from a KiwiSDR receiver on the internet |

**Contents:**
[Quick start](#quick-start) ·
[Build](#build) ·
[Decoder](#decoder) ·
[Spectrogram](#spectrogram) ·
[Encoder](#encoder) ·
[Live from a KiwiSDR](#live-from-a-kiwisdr) ·
[Use in another program](#use-in-another-program) ·
[Tests](#tests) ·
[Troubleshooting](#troubleshooting) ·
[License and credits](#license-and-credits)

## Quick start

The [releases](https://github.com/Ulterior/express8c/releases) have ready-made programs that need no installation: `windows-x64.zip`
for a PC and `raspberry-pi-arm64.tar.gz` for the [Raspberry Pi](#raspberry-pi). On Linux, build it:

```sh
sudo apt-get install gcc libfftw3-dev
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
sudo apt-get install gcc libfftw3-dev
./build_linux.sh
```

Tested with gcc 11, 13 and 14, and with clang.

### Raspberry Pi

It needs a 64-bit Raspberry Pi OS; `uname -m` must print `aarch64`. The
[release](https://github.com/Ulterior/express8c/releases) has a package for it, which needs no installation:

```sh
tar xzf express8c-*-raspberry-pi-arm64.tar.gz
cd express8c-*-raspberry-pi-arm64
./express8c_decode_c wavs/240822_182015.wav 2
examples/kiwi-sdr-skimmer/kiwi-sdr-skimmer 20m
```

The last command decodes [live from a KiwiSDR](#live-from-a-kiwisdr).

To build it on the Raspberry Pi, do the same as on [Linux](#linux). To cross-compile it, set `CC=aarch64-linux-gnu-gcc`
and `FFTW_DIR`; `LDFLAGS=-static` makes a decoder and an encoder that run on every 64-bit ARM Linux.

Decoding times on a Raspberry Pi 5 with 4 threads, at depth 3 with `--extra-deep`, the slowest setting. That is version 1.6.0 live from KiwiSDR
receivers, 2,453 slots in ten hours, nearly all on 20 m. A slot lasts 15 s, so it keeps up easily:

| Messages in the slot | Slots | Mean | 95% are faster than | Longest |
|---|---|---|---|---|
| 0 to 9 | 325 | 0.3 s | 0.6 s | 1.2 s |
| 10 to 29 | 420 | 0.9 s | 1.7 s | 2.3 s |
| 30 to 49 | 970 | 2.1 s | 2.8 s | 3.9 s |
| 50 to 69 | 701 | 2.4 s | 3.2 s | 4.4 s |
| 70 to 85 | 37 | 3.2 s | 4.3 s | 4.5 s |

In version 1.7 the search for [expected messages](#expected-messages) comes on top, on a PC about 0.13 s. Version 1.8 has not been measured on a Raspberry Pi yet. On a PC it takes
30 to 45% longer than 1.7, so the longest slots should stay below 8 s. At depth 3 without `--extra-deep` a busy slot
takes about 0.3 s.

The Raspberry Pi finds the same messages as a PC: in an emulator the ARM decoder prints exactly what the PC prints for all 54 test recordings.

### Windows

The [release](https://github.com/Ulterior/express8c/releases) has a package for it: unpack `express8c-*-windows-x64.zip` and run the
programs in it, see [below](#running-it-on-windows). To build it yourself, install [MSYS2](https://www.msys2.org), open its UCRT64 shell and run:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-fftw
./build_windows.sh
```

In the MINGW64 shell the packages are `mingw-w64-x86_64-gcc` and
`mingw-w64-x86_64-fftw`. The `.exe` files are statically linked, so they need no
extra DLLs and can be copied to another PC. Copy `cty.dat` too if you use `--cty.dat`. Visual Studio's compiler is not
supported. The top of `build_windows.sh` explains cross-compiling from Linux.

The Windows decoder has been built in MSYS2 (UCRT64) and run on a Windows PC. In tests
under Wine it prints exactly what the Linux one prints. In the recordings that the encoder
makes, a few samples differ from Linux by 1, the smallest step.

#### Running it on Windows

Run the programs with backslashes in the paths, and set an environment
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
| `FT8_THREADS` | 4 | Most threads the decoder can use, and how many it uses by default. `1` builds without threading. |
| `CC` | `gcc` | Compiler. When cross-compiling: `x86_64-w64-mingw32-gcc` for Windows, `aarch64-linux-gnu-gcc` for the Raspberry Pi. |
| `CFLAGS` | `-O3 -fomit-frame-pointer` | Optimisation flags |
| `FFTW_DIR` | system FFTW | Folder with FFTW's `include/` and `lib/` |
| `LDFLAGS` | none | Linux only: linker flags, for example `-static` |

```sh
FT8_THREADS=8 ./build_linux.sh
```

## Decoder

```
express8c_decode_c <wav> [depth] [hashtable_file] [--png[=FILE]] [--extra-deep] [--json] [--cty.dat[=FILE]]
```

| Argument | Default | Meaning |
|---|---|---|
| `<wav>` | required | Recording to decode, see [Input](#input) |
| `depth` | 1, or 2 with `--extra-deep` | 1, 2 or 3: how hard to search, see [Depth](#depth) |
| `hashtable_file` | none | Remembers callsigns between runs, see [Hashed callsigns](#hashed-callsigns) |
| `--png` | off | Draw a [spectrogram](#spectrogram) next to the WAV, with the extension `.png` |
| `--png=FILE` | off | Draw it to `FILE` |
| `--extra-deep` | off | Decode weaker signals; takes longer, see [below](#--extra-deep) |
| `--json` | off | Print each message as a [JSON](#json) object |
| `--cty.dat` | off | Add the [country of the caller](#country-of-the-caller) |
| `--cty.dat=FILE` | off | The same with your own `cty.dat` |

The `--` options can stand anywhere. The others go by position, so to give a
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

| Depth | How it works | Decodes in the 54 test recordings | Time, 1 thread | Time, 4 threads |
|---|---|---|---|---|
| 1 | One stage, basic error correction | 353 | 18 ms | 12 ms |
| 2 | Three stages, stronger error correction, a second try for signals that do not decode | 430 | 40 ms | 26 ms |
| 3 | All of depth 2, then weaker candidates and harder error correction on what is left | 447 | 82 ms | 50 ms |
| 2 `--extra-deep` | All of depth 2, then follows the phase of the signals that are left, see [below](#--extra-deep) | 535 | 198 ms | 120 ms |
| 3 `--extra-deep` | The same, and tries harder | 541 | 285 ms | 167 ms |

The times are averages per recording for the whole program, including its start, on a
machine with 2 CPU cores. The program uses about 19 MB of memory, and up to 35 MB with `--extra-deep`.

After each pass the decoder subtracts the signals it found, so weaker ones
underneath can be decoded next.

Depth 3 keeps every message that depth 2 finds, and adds to them. Before version 1.3 it could miss some.

### `--extra-deep`

Decodes signals that are 0.8 to 1.4 dB weaker than depth 2 does, and many more next to strong ones, but takes
3 to 5 times as long. It works in these steps:

1. It runs the normal decoder at depth 2 and keeps every message, so nothing it finds can get lost.
2. It takes these signals out of the recording with refined timing, and looks at what is left in another way. The normal
   soft decisions compare tones within groups of up to 3 symbols. Now the decoder follows the phase and strength of a signal
   through all 79 symbols.
3. If a signal is there but does not decode, it tries more: as if another station hit some of the tones, with the noise of each tone
   measured by itself, with both, and 5 or 10 ms beside the best time. At depth 3 it goes up to 15 ms and 0.5 Hz beside it.
4. It takes the signals out once more, in a way that leaves stations only a few Hz away in place, and looks again.
5. At depth 3 it looks at what is still left as depth 3 does without the option.
6. It takes the signals out once more, those that overlap together, and looks again.
7. It makes what is left equally strong in every small piece of time and frequency, and looks twice more, with pieces of different size. Here it may also assume
   that a message is a `CQ`.

In the output a `*` after the SNR, like `-24*`, marks the messages that only the steps 2 to 4, 6 and 7 found.

Synthetic signals at depth 2, each decoded with and without the option, in version 1.4:

| | Without | `--extra-deep` | Gain |
|---|---|---|---|
| Plain noise | 53.4% | 76.2% | +1.4 dB |
| Slow fading | 77.2% | 84.2% | +1.0 dB |
| Fast fading | 76.2% | 81.6% | +0.8 dB |
| Drift up to ±2 Hz | 62.3% | 73.0% | +0.9 dB |
| Noise pulses | 71.0% | 81.2% | +1.4 dB |
| Next to a strong signal | 66.7% | 84.0% | – |
| Busy band | 71.2% | 79.0% | – |

- In the 54 test recordings it finds 105 more messages than depth 2 and loses none. At depth 3 it finds 94 more.
- It works at depth 2 and 3. If you give no depth, it uses depth 2.
- Of 33,974 synthetic signals it gained 3,695 at depth 2 and 4,159 at depth 3, and lost none that depth 2 finds.
- In 2,693 slots from KiwiSDR receivers version 1.8 finds 113,953 messages at depth 3, and 18,504 [expected ones](#expected-messages) on top.
- False decodes in these 2,450 synthetic recordings: 16 at depth 2 instead of 6, and 17 at depth 3 instead of 11. In
  3,000 recordings of noise alone there were none, and in 1,000 none with version 1.8.
- `--refine-fix` of earlier versions still works at depth 2. Depth 3 and `--extra-deep` include it.

[OPTIMIZATIONS.md](OPTIMIZATIONS.md#extra-deep-decoding-version-14) has the method and all measurements.

### Output

Results go to standard output, one line per message, after a header line. The fields
are separated by a comma and a space.

| Column | Meaning |
|---|---|
| `filename` | WAV name as you gave it |
| `index` | Number of the message, from 0 |
| `message` | Decoded text |
| `sync` | Strength of the synchronisation tones relative to the noise |
| `SNR` | Signal-to-noise ratio in dB in 2500 Hz bandwidth, not below -24. A `*` after it: deep search, only [`--extra-deep`](#--extra-deep) found this message |
| `dr` | Start time in seconds relative to the nominal start, which is 0.5 s into the slot |
| `freq` | Frequency of the lowest tone in Hz |
| `nap` | Type of a-priori information used; always 0 in this program |
| `qual` | Quality: near 1 is a clean decode, near 0 or negative is marginal and more likely false |
| `country` | Only with `--cty.dat`: [country of the caller](#country-of-the-caller) |

- Messages come in the order they were decoded, not sorted by frequency or strength.
- At most 200 messages are printed.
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

### JSON

With `--json` each message is a JSON object on a line of its own, without a header line:

```sh
./express8c_decode_c wavs/240822_182015.wav 2 --json
```

```
{"file": "wavs/240822_182015.wav", "index": 0, "message": "UA3LID RW3DW KO84", "snr": 4, "dt": 0.5, "freq": 908.9, "sync": 85.9, "quality": 1.00, "extra_deep": false, "expected": false}
```

These are the [columns above](#output); `extra_deep` is true where they have a `*`. `expected` is only true in `kiwi-sdr-skimmer`, for
[expected messages](#expected-messages). If no message was found, nothing is printed.

### Country of the caller

`--cty.dat` adds a last column with the country of the station that sends the message:

```sh
./express8c_decode_c wavs/240822_182015.wav 2 --cty.dat
```

```
filename, index, message, sync, SNR, dr, freq, nap, qual, country
wavs/240822_182015.wav, 0, UA3LID RW3DW KO84, 85.9, 4, 0.5, 908.9, 0, 1.00, European Russia
wavs/240822_182015.wav, 1, CQ G0FHM JO02, 26.4, 0, 0.5, 577.6, 0, 1.00, England
...
```

The column is empty if the country or the sender is unknown, as in `<...>`. One name has a comma in it: `Juan de Nova, Europa`.

With `--json` it adds more about the caller:

```sh
./express8c_decode_c wavs/240822_182015.wav 2 --json --cty.dat
```

```
{"file": "wavs/240822_182015.wav", "index": 0, "message": "UA3LID RW3DW KO84", "snr": 4, "dt": 0.5, "freq": 908.9, "sync": 85.9, "quality": 1.00, "extra_deep": false, "expected": false, "caller": {"callsign": "RW3DW", "country": "European Russia", "prefix": "UA", "continent": "EU", "cq_zone": 16, "itu_zone": 29, "latitude": 53.65, "longitude": 41.37, "utc_offset": 4, "wae_only": false}}
```

| Field of `caller` | Meaning |
|---|---|
| `callsign` | The sender |
| `country` | Full name of the country or DXCC entity |
| `prefix`, `continent` | Its main prefix, and `EU`, `AS`, `AF`, `NA`, `SA`, `OC` or `AN` |
| `cq_zone`, `itu_zone` | Zones, also for callsigns and prefixes with a zone of their own |
| `latitude`, `longitude` | Middle of the country, in degrees; north and east are positive |
| `utc_offset` | Local time ahead of UTC, in hours |
| `wae_only` | true if only the Worked All Europe award counts it as a country |

- If the country is unknown, `caller` has only the callsign. If the sender is unknown, there is no `caller`.
- The list `cty.dat` is next to the program. For a newer one, replace it with the one from
  [country-files.com](https://www.country-files.com), or name it with `--cty.dat=FILE`.
- The search follows WSJT-X and [Callsign-lookup](https://github.com/Ulterior/Callsign-lookup).

### Hashed callsigns

FT8 shortens some callsigns to a hash. The decoder can show such a callsign only if
it has heard it in full before:

- `<...>` is a hashed callsign that is not known
- `<IK8HEQ>` is a hashed callsign that was recognised, also if it was heard in full only later in the same slot, as long as
  the decoder then comes across the message again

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
| `FT8_NTHREADS=N` | Use `N` threads, from 1 to the number built in (4). Other values are ignored. |
| `FT8_NOAVX2=1` | Do not use AVX2 |

The decoder uses AVX2 if the CPU has it. Without it, decoding takes about 20% longer.
When you decode many files, it is more efficient to run several decoders at once with
one thread each:

```sh
ls wavs/*.wav | FT8_NTHREADS=1 xargs -P "$(nproc)" -I{} sh -c './express8c_decode_c "{}" 2 > "$(basename "{}" .wav).csv" 2>/dev/null'
```

### Exit codes

| Code | Meaning |
|---|---|
| 0 | Decoded, even if no message was found, or the spectrogram or callsign file could not be written |
| 1 | The WAV file cannot be opened or has the wrong format, or `cty.dat` cannot be read |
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

## Live from a KiwiSDR

[KiwiSDR](http://kiwisdr.com) receivers are shortwave radios that their owners share on the internet. `kiwi-sdr-skimmer`
connects to one, decodes every 15-second slot and prints the messages. **Enter** changes to another receiver, Ctrl+C
stops:

```sh
kiwi-sdr-skimmer <band or frequency in kHz> [address] [options]
```

| Command | Does |
|---|---|
| `./kiwi-sdr-skimmer` | shows the help |
| `./kiwi-sdr-skimmer 20m` | decodes 20 m, on a random receiver from the list |
| `./kiwi-sdr-skimmer 17m sa4bna.hopto.org:8073` | decodes 17 m, on this receiver |
| `./kiwi-sdr-skimmer 14090` | decodes at another frequency, here 14090 kHz |
| `./kiwi-sdr-skimmer 20m --depth 3 --extra-deep > messages.txt` | finds more weak signals, and writes only the messages to a file |
| `./kiwi-sdr-skimmer 20m --output log.txt` | shows the messages, and writes everything to a file |
| `./kiwi-sdr-skimmer 20m --cty.dat` | shows the country of the caller after each message |
| `./kiwi-sdr-skimmer 20m --json --cty.dat > messages.json` | writes them as JSON, with the country of the caller |

A band stands for its usual FT8 frequency:

| Band | 160m | 80m | 60m | 40m | 30m | 20m | 17m | 15m | 12m | 10m |
|---|---|---|---|---|---|---|---|---|---|---|
| kHz | 1840 | 3573 | 5357 | 7074 | 10136 | 14074 | 18100 | 21074 | 24915 | 28074 |

The program is in the folder `examples/kiwi-sdr-skimmer`, in the release packages and after building. The package for the
Raspberry Pi needs Raspberry Pi OS 11 (Bullseye) or newer. In the Windows Command Prompt, type `kiwi-sdr-skimmer.exe`
instead of `./kiwi-sdr-skimmer`.

The output looks like this, here from a test server that plays recordings:

```
connecting to 127.0.0.1:18201, chosen at random
receiving 127.0.0.1:18201, 14074.000 kHz USB, -80 dBm
---- 12:02:30 UTC  127.0.0.1:18201  -80 dBm
120230    1   0.6   941 ~  CQ OD5ZZ KM74
120230   -1   1.0  1717 ~  SB0M IK8HEQ 73
120230   -3   0.9  2714 ~  AH6T IU8DON JM78
120230   -4   0.3   517 ~  Z37CXY A2NEW R-13
120230  -22   0.9  1276 ~  YO9BZK EA6ABR R-13
120230  -17   1.0  2011 ~  RD4AAK EA1FAW 73
6 messages, decoded in 0.03 s
```

The columns are the time (UTC), SNR in dB, time offset in s, audio frequency in Hz and the message, as in WSJT-X. With `--extra-deep` there can be a mark after the SNR:

| Mark | Meaning |
|---|---|
| none | Found by the normal decoder |
| `*` | Deep search: only [`--extra-deep`](#--extra-deep) found it |
| `^` | Confirmed prediction: the program [expected this message](#expected-messages) from what it had heard before, looked for it, and found it in the audio |

With `--cty.dat` the [country of the caller](#country-of-the-caller) follows:

```
085800   -7   1.1  1412 ~  KG6JDX F4DUZ 73         France
085800  -21*  1.0  1507 ~  CQ DL4MWH JO50          Fed. Rep. of Germany
085800  -24^  1.0  1230 ~  CQ LZ1KCP KN22          Bulgaria
```

With `--json` the messages are [JSON](#json) objects instead, with these fields in place of `file` and `index`:

| Field | Meaning |
|---|---|
| `time` | Start of the slot, UTC |
| `receiver`, `level_dbm`, `received` | Address of the receiver, level of its signal, and the part of the slot that arrived, 1 for all of it |
| `dial_khz`, `rf_khz` | Frequency of the receiver, and of the lowest tone of the signal |

**The delay.** The audio arrives late, often by more than a second, because of the receiver's buffer and the network. The
program measures this with the time offsets of the first messages and corrects it, so that later slots are complete and
their offsets are near 0. It takes one or two slots after each change of the receiver.

**Quiet receivers.** After 5 slots in a row without a message the program goes on to another receiver of the list, because
this one may have no antenna or hear nothing on this band. It does so with an address you give, too. To stay with your
address, use `--list` with an empty file.

**The list.** `kiwi_receivers.txt`, next to the program, holds 823 receivers. Without an address the program takes them
in random order, and so it does when you press Enter. If a receiver is full, does not answer or stops sending, it prints the error and goes on to another
one; an address you give is tried first. You can edit the list: one address per line. Addresses with `https://` are not supported.

| Option | Default | Meaning |
|---|---|---|
| `--depth N` | 3 | Depth, 1 to 3 |
| `--extra-deep` | off | As in the [decoder](#--extra-deep), and also looks for [expected messages](#expected-messages); needs depth 2 or 3 |
| `--json` | off | Print each message as a [JSON](#json) object |
| `--cty.dat`, `--cty.dat=FILE` | off | Add the [country of the caller](#country-of-the-caller) |
| `--user NAME` | `express8c` | Shown to the owner in the list of users; your callsign is a good choice |
| `--password PW` | none | Only sent to the address you give |
| `--list FILE` | `kiwi_receivers.txt` | Another list; an empty file makes it stay with the address you give |
| `--cf HZ`, `--bw HZ` | 1500, 2400 | Centre and width of the received audio band |
| `--save FOLDER` | off | Also saves every slot as a WAV file. The folder has to exist |
| `--output FILE` | off | Also writes [everything](#the-log-file) to this file |

### Expected messages

To read a message that can be anything, a signal needs a certain strength. To tell whether a message that is known already is there takes much less. So
with `--extra-deep` the program remembers what it has received. After each slot it looks for the stations of the last 2 minutes that it has not
heard now, with the messages they may send:

- what they have sent before,
- the next steps of their contacts: a report from -26 to +24 dB with or without `R`, `RRR`, `RR73`, `73`,
- `CQ` with their locator,
- a call to each station that has called `CQ` or ended a contact in one of the last two slots of the other half of the minute, if the locator of the caller is known.

It looks near the frequency where the station itself was sending, and on that of its partner. These confirmed predictions have a `^` after the SNR. A
station that was never heard before cannot be found in this way.

| 2,693 slots, nearly all on 20 m, depth 3 with `--extra-deep`, version 1.8 | Messages |
|---|---|
| Found by the decoder | 113,953 |
| Expected messages on top | 18,504 (16.2%) |
| Of these the same text as in the last 2 minutes | 14,149 |
| Of these another text | 4,355 |

About 1 to 2 in 1,000 of them are false, and at most 1 in 20 of the calls to a station that has just called `CQ` or ended a contact, which are 4% of them. [OPTIMIZATIONS.md](OPTIMIZATIONS.md#expected-messages-version-17) tells how that was measured. The memory starts anew
with each receiver, only the locators stay.

### The log file

`--output FILE` writes a log for looking at a run later; the screen stays the same. It has the settings, every connection and error,
and every slot with its messages. A new run adds to the file. Each line starts with the time (UTC) and its kind:

```
2026-12-28 06:32:00  note   connecting to 127.0.0.1:18602, chosen at random
2026-12-28 06:33:00  slot   receiver=127.0.0.1:18602 level=-80 received=1.00 delay=2.50 rms=1078 peak=9308 messages=8 decode_s=0.11 ready_s=2.7
2026-12-28 06:33:00  msg      -5    1.9 1717.8  25.1  0.93  SB0M IK8HEQ R-16 | Italy
```

| Kind | Meaning |
|---|---|
| `start` | Version and settings, without the password |
| `note` | What the program also tells on the screen, such as a change of the receiver |
| `slot` | A slot: receiver, level in dBm, part that arrived, corrected delay in s, mean and highest sample value, number of messages, time for decoding, and how long after the end of the slot the messages were there |
| `msg` | A message: SNR in dB, with `*` for the deep search, if only `--extra-deep` found it, and `^` for a [confirmed prediction](#expected-messages), time offset in s, audio frequency in Hz, `sync` and `qual` as in the [output of the decoder](#output) (with a `^`: how far it is above chance, in standard deviations, and the share of the symbols whose strongest tone is the right one), message, and with `--cty.dat` the country |
| `skip` | A slot that was not decoded, and why |

For `start` and `note` the time is that of the event, for the others the start of the slot. After each slot the file is written to the disk, so a
power cut costs one slot at most.

The computer's clock should be right to about a second. Windows and Raspberry Pi OS set it over the network. On the
Raspberry Pi, `timedatectl` must show `System clock synchronized: yes`; on Windows, use "Sync now" in the time settings. Many receivers limit the time per day for each user.

The source is small and uses no other libraries: `kiwi_sdr_skimmer.c` is the program, `kiwi.c` the receiver,
`websocket.c` the connection and `skimmer_log.c` the log file.

## Use in another program

Compile `csrc/*.c` and `decode_ft8.c` into your program. Keep
`-std=gnu17 -ffp-contract=off -DFT8_THREADS=4` and link with `-lfftw3f -lm -lpthread`.
On Windows, also use `-Wa,-muse-unaligned-vector-move`; without it the AVX2 code can
crash.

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
gcc -O3 -std=gnu17 -ffp-contract=off -Wno-psabi -DFT8_THREADS=4 -I. -Icsrc example.c decode_ft8.c csrc/*.c -o example -lfftw3f -lm -lpthread
```

`decodeParamsFT8` has these settings:

| Field | Default | Meaning |
|---|---|---|
| `audio_samples` | none | 180000 samples, always read in full |
| `ndepth` | 1 | Depth, 1 to 3 |
| `nfa`, `nfb` | 200, 4007 | Band to search in Hz, limited to 100 to 4910 |
| `nfqso` | 1500 | Candidates within 10 Hz of this frequency are tried first |
| `extra_deep` | false | As `--extra-deep`; needs depth 2 or 3 |
| `memory`, `slot` | none | For slots that follow each other: also look for [expected messages](#expected-messages), see below |
| `apriori` | false | Use known callsigns to decode weaker signals, see [below](#known-callsigns) |
| `myCall`, `hisCall` | none | Callsigns for `apriori`, in capital letters |
| `nqsoprogress` | 0 | How far the contact has got, 0 to 5, for `apriori` |

- In a `decodeResult`, `extra_deep` is true if only the extra deep steps found the message.
- For [expected messages](#expected-messages) make a `ft8_memory *memory = ft8_memory_new()`, set `p.memory = memory` and `p.slot` to the number of the slot, for
  example the UTC time in seconds divided by 15, and decode one slot after the other. In their `decodeResult` `expected` is true. Call `ft8_memory_clear(memory)` when
  the receiver or the band changes, and `ft8_memory_free(memory)` at the end. One memory is for one decode at a time.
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
| Normal | 10 | 138 |
| `extra_deep` | 150 | 215 |

In 1,500 recordings of noise alone it decoded nothing. It takes about 20% longer. Versions before 1.1.1
skipped many of these signals.

## Tests

The scripts run on Linux and need bash. Run them from this folder after building.

| Command | Does |
|---|---|
| `./regress.sh` | Compares the 54 recordings with the reference results at depth 2 |
| `./regress3.sh` | The same at depth 3 |

`BIN=./other_build` in front of a script tests another decoder.

The references are the output of version 1.3, and 1.4 gives the same there. At depth 2 it finds every message that the original express8 decoder
finds in these recordings, and 27 more; at depth 3 it finds 33 more and misses one. A test also passes if only the sync strength or the quality differs slightly;
`regress.sh` lists such recordings.

| Folder | Holds |
|---|---|
| `wavs/` | 34 separate recordings |
| `contwav/` | 20 consecutive slots |
| `goldens/`, `goldens3/` | Reference results at depth 2 and 3 |
| `csrc/` | The decoder |
| `examples/kiwi-sdr-skimmer/` | [Live decoding from a KiwiSDR](#live-from-a-kiwisdr) |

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
| `fftw3.h not found` | Install FFTW or set `FFTW_DIR` ([Build](#build)). |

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

The country list `cty.dat` is by [Jim Reisert, AD1C](https://www.country-files.com).
