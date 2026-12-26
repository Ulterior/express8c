# express8c: FT8 decoder and encoder in C

express8c decodes 15-second FT8 recordings and makes FT8 test signals. The decoder
is a C port of the WSJT-X FT8 decoder. It runs on Linux, Windows and the Raspberry Pi and needs only
FFTW (single precision) to build. [OPTIMIZATIONS.md](OPTIMIZATIONS.md) explains how
it was made fast.

**Decodes signals down to about -23 dB SNR, up to about 1.8 dB weaker than the standard WSJT-X decoder does.** See
[Sensitivity](#sensitivity).

**New in 1.3: more signals at depth 2 and 3, and nothing gets lost.** A signal that does not decode gets a
[second try](OPTIMIZATIONS.md#keep-everything-and-a-second-try), a little beside its best time and frequency. Depth 3 and
[`--extra-deep`](#--extra-deep) now keep every message that depth 2 finds. Messages in the 54 test recordings:

| | 1.2.1 | 1.3 |
|---|---|---|
| Depth 1 | 353 | 353 |
| Depth 2 | 417 | 430 |
| Depth 3 | 429 | 447 |
| Depth 2, `--extra-deep` | 458 | 481 |
| Depth 3, `--extra-deep` | 464 | 494 |

**New in 1.1: [`--extra-deep`](#--extra-deep)** decodes signals that are about 1 dB weaker, and many
more next to strong ones. Since 1.1.1, [known callsigns](#known-callsigns) help with many more signals in the library.
1.1.3 finds the same as 1.1.2 and is 9 to 17% faster. 1.1.4 adds ready-made programs for the
[Raspberry Pi](#raspberry-pi).

**New in 1.2: [`kiwi-sdr-skimmer`](#live-from-a-kiwisdr)** decodes FT8 live from a KiwiSDR receiver on the internet and
prints the messages in the terminal. It needs no radio and no sound card.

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
badly there, so it could be among the 217 never checked. Since version 1.2.1 all of them are checked:

| Messages in the 54 test recordings | 1.2.0 | 1.2.1 |
|---|---|---|
| Depth 1 | 343 | 353 |
| Depth 2 | 403 | 417 |
| Depth 3 | 415 | 429 |
| Depth 2, `--extra-deep` | 444 | 458 |
| Depth 3, `--extra-deep` | 448 | 464 |

Every message found before is still found. [More about it](OPTIMIZATIONS.md#strong-signals-that-were-missed)

### Example and speed

![Spectrogram of a recording with 25 decoded messages](docs/spectrogram.png)

This is what `./express8c_decode_c wavs/241002_075830.wav 2 --png=busy.png` draws, see
[Spectrogram](#spectrogram).

**Decoding speed comparison** on 2 cores of an Intel Xeon server (virtual machine, 8 GB of memory, Linux x64):

| Project | Depth 1 ST | Depth 2 ST | Depth 3 ST | Depth 1 MT4 | Depth 2 MT4 | Depth 3 MT4 |
|---|---|---|---|---|---|---|
| [express8c](https://github.com/Ulterior/express8c) (C) | 15 ms | 36 ms | 87 ms | 9 ms | 22 ms | 52 ms |
| [express8js](https://github.com/Ulterior/express8js) (JavaScript, Node.js 22) | 117 ms | 240 ms | 481 ms | – | – | – |
| [express8net](https://github.com/Ulterior/express8net) (C#, .NET 10) | 48 ms | 94 ms | 162 ms | 27 ms | 54 ms | 92 ms |
| [express8java](https://github.com/Ulterior/express8java) (Java 21) | 71 ms | 132 ms | 221 ms | 38 ms | 74 ms | 123 ms |
| [express8rust](https://github.com/Ulterior/express8rust) (Rust) | 18 ms | 39 ms | 78 ms | 11 ms | 24 ms | 45 ms |

ST is 1 thread and MT4 is 4 threads, which share the 2 cores here. The times are averages per 15-second recording over the
54 test recordings, for the decoding alone, once the program has warmed up. express8js always uses 1 thread.

express8c 1.3 finds more messages than the other four, which do not have its [second try](OPTIMIZATIONS.md#keep-everything-and-a-second-try) yet: 430 instead of 417 at depth 2 and
447 instead of 429 at depth 3.

With `--extra-deep` express8c finds 481 messages at depth 2 and 494 at depth 3, the others 458 and 464:

| Project | Depth 2 ST | Depth 3 ST | Depth 2 MT4 | Depth 3 MT4 |
|---|---|---|---|---|
| [express8c](https://github.com/Ulterior/express8c) (C) | 94 ms | 146 ms | 57 ms | 85 ms |
| [express8js](https://github.com/Ulterior/express8js) (JavaScript, Node.js 22) | 602 ms | 1152 ms | – | – |
| [express8net](https://github.com/Ulterior/express8net) (C#, .NET 10) | 185 ms | 319 ms | 110 ms | 179 ms |
| [express8java](https://github.com/Ulterior/express8java) (Java 21) | 312 ms | 529 ms | 172 ms | 290 ms |
| [express8rust](https://github.com/Ulterior/express8rust) (Rust) | 91 ms | 176 ms | 53 ms | 99 ms |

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
examples/kiwi-sdr-skimmer/kiwi-sdr-skimmer 14074
```

The last command decodes [live from a KiwiSDR](#live-from-a-kiwisdr).

To build it on the Raspberry Pi, do the same as on [Linux](#linux). To cross-compile it, set `CC=aarch64-linux-gnu-gcc`
and `FFTW_DIR`; `LDFLAGS=-static` makes a decoder and an encoder that run on every 64-bit ARM Linux.

Decoding times of version 1.1.4 on a Raspberry Pi 5. Version 1.3 finds more, see the last columns, and on a PC it takes about 25% longer
at depth 2, 40% at depth 3, and with `--extra-deep` 40% at depth 2 and 10% at depth 3:

| Recording | Threads | Depth 1 | Depth 2 | Depth 3 | Depth 2, `--extra-deep` | Depth 3, `--extra-deep` | Messages, 1.1.4 | Messages, 1.3 |
|---|---|---|---|---|---|---|---|---|
| `wavs/240822_182015.wav` | 4 | 39 ms | 87 ms | 98 ms | 149 ms | 237 ms | 8 at depth 2 | 8 at depth 2, 9 with `--extra-deep` |
| `wavs/241002_075830.wav` | 4 | | 107 ms | | 396 ms | | 22 at depth 2, 24 with `--extra-deep` | 25 at depth 2, 28 with `--extra-deep` |
| `wavs/240822_182015.wav` | 1 | | 167 ms | | | | | |

Version 1.1.4 found the same messages there as on a PC. In an emulator the ARM decoder prints exactly what the PC prints for all 54
test recordings.

### Windows

Install [MSYS2](https://www.msys2.org), open its UCRT64 shell and run:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-fftw
./build_windows.sh
```

In the MINGW64 shell the packages are `mingw-w64-x86_64-gcc` and
`mingw-w64-x86_64-fftw`. The `.exe` files are statically linked, so they need no
extra DLLs and can be copied to another PC. Visual Studio's compiler is not
supported. The top of `build_windows.sh` explains cross-compiling from Linux.

The Windows decoder has been built in MSYS2 (UCRT64) and run on a Windows PC. In tests
under Wine it prints exactly what the Linux one prints. In the recordings that the encoder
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

| Depth | How it works | Decodes in the 54 test recordings | Time, 1 thread | Time, 4 threads |
|---|---|---|---|---|
| 1 | One stage, basic error correction | 353 | 18 ms | 12 ms |
| 2 | Three stages, stronger error correction, a second try for signals that do not decode | 430 | 42 ms | 28 ms |
| 3 | All of depth 2, then weaker candidates and harder error correction on what is left | 447 | 93 ms | 57 ms |
| 2 `--extra-deep` | All of depth 2, then follows the phase of the signals that are left, see [below](#--extra-deep) | 481 | 100 ms | 64 ms |
| 3 `--extra-deep` | The same, and tries harder | 494 | 153 ms | 90 ms |

The times are averages per recording for the whole program, including its start, on a
machine with 2 CPU cores. The program uses 18 to 20 MB of memory, or 23 MB with `--extra-deep`.

After each pass the decoder subtracts the signals it found, so weaker ones
underneath can be decoded next.

Depth 3 keeps every message that depth 2 finds, and adds to them. Before version 1.3 it could miss some.

### `--extra-deep`

Decodes signals that are 0.8 to 1.4 dB weaker than depth 2 does, and many more next to strong ones, but takes
about 2.5 times as long. It works in three steps:

1. It runs the normal decoder at depth 2 and keeps every message, so nothing it finds can get lost.
2. It takes these signals out of the recording with refined timing, and looks at what is left in another way. The normal
   soft decisions compare tones within groups of up to 3 symbols. Now the decoder follows the phase and strength of a signal
   through all 79 symbols.
3. If a signal is there but does not decode, it gets a second try here, too, 5 or 10 ms beside the best time. At depth 3 there
   are more tries, up to 15 ms and 0.5 Hz beside it.

Synthetic signals at depth 2, each decoded with and without the option:

| | Without | `--extra-deep` | Gain |
|---|---|---|---|
| Plain noise | 53.4% | 75.9% | +1.4 dB |
| Slow fading | 76.9% | 84.0% | +1.0 dB |
| Fast fading | 75.7% | 81.2% | +0.8 dB |
| Drift up to ±2 Hz | 62.9% | 73.8% | +0.9 dB |
| Noise pulses | 71.1% | 81.0% | +1.4 dB |
| Next to a strong signal | 67.4% | 82.1% | – |
| Busy band | 69.8% | 76.9% | – |

- In the 54 test recordings it finds 51 more messages than depth 2 and loses none. With depth 3 it finds 64 more.
- It works at depth 2 and 3. If you give no depth, it uses depth 2.
- Of 34,027 synthetic signals it gained 3,482 at depth 2 and 3,964 at depth 3, and lost none that depth 2 finds. A signal
  that only depth 3 without the option finds can be missing, but that is rare.
- False decodes in these 2,450 synthetic recordings: 6 at depth 2 instead of 4, and 8 at depth 3 instead of 10. In
  6,000 recordings of noise alone there were none.
- `--refine-fix` of earlier versions still works at depth 2. Depth 3 and `--extra-deep` include it.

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

## Live from a KiwiSDR

[KiwiSDR](http://kiwisdr.com) receivers are shortwave radios that their owners share on the internet. `kiwi-sdr-skimmer`
connects to one, decodes every 15-second slot and prints the messages. **Enter** changes to another receiver, Ctrl+C
stops:

```sh
kiwi-sdr-skimmer <frequency in kHz> [address] [options]
```

| Command | Does |
|---|---|
| `./kiwi-sdr-skimmer` | shows the help |
| `./kiwi-sdr-skimmer 14074` | decodes 20 m, on a random receiver from the list |
| `./kiwi-sdr-skimmer 18100 sa4bna.hopto.org:8073` | decodes 17 m, on this receiver |
| `./kiwi-sdr-skimmer 14074 --depth 3 --extra-deep > log.txt` | finds more weak signals, and writes only the messages to a file |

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

The columns are the time (UTC), SNR in dB, time offset in s, audio frequency in Hz and the message, as in WSJT-X.

**The delay.** The audio arrives late, often by more than a second, because of the receiver's buffer and the network. The
program measures this with the time offsets of the first messages and corrects it, so that later slots are complete and
their offsets are near 0. It takes one or two slots after each change of the receiver.

**The list.** `kiwi_receivers.txt`, next to the program, holds 823 receivers. Without an address the program takes them
in random order, and so it does when you press Enter. If a receiver is full, does not answer or stops sending, it prints the error and goes on to another
one; an address you give is tried first. You can edit the list: one address per line. Addresses with `https://` are not supported.

| Option | Default | Meaning |
|---|---|---|
| `--depth N` | 3 | Depth, 1 to 3 |
| `--extra-deep` | off | As in the [decoder](#--extra-deep); needs depth 2 or 3 |
| `--user NAME` | `express8c` | Shown to the owner in the list of users; your callsign is a good choice |
| `--password PW` | none | Only sent to the address you give |
| `--list FILE` | `kiwi_receivers.txt` | Another list; an empty file makes it stay with the address you give |
| `--cf HZ`, `--bw HZ` | 1500, 2400 | Centre and width of the received audio band |
| `--save FOLDER` | off | Also saves every slot as a WAV file |

The computer's clock should be right to about a second. Windows and Raspberry Pi OS set it over the network. On the
Raspberry Pi, `timedatectl` must show `System clock synchronized: yes`; on Windows, use "Sync now" in the time settings. Many receivers limit the time per day for each user.

The source is small and uses no other libraries: `kiwi_sdr_skimmer.c` is the program, `kiwi.c` the receiver and
`websocket.c` the connection.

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
| Normal | 7 | 163 |
| `extra_deep` | 132 | 217 |

In 1,500 recordings of noise alone it decoded nothing. It takes about 20% longer. Versions before 1.1.1
skipped many of these signals.

## Tests

The scripts run on Linux and need bash. Run them from this folder after building.

| Command | Does |
|---|---|
| `./regress.sh` | Compares the 54 recordings with the reference results at depth 2 |
| `./regress3.sh` | The same at depth 3 |

`BIN=./other_build` in front of a script tests another decoder.

The references are the output of version 1.3. At depth 2 it finds every message that the original express8 decoder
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
