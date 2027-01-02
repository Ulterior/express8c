# Optimizations

How the decoder was made faster, how it was checked that no signals are lost, and how it can find more.

[What did not work](#what-did-not-work) comes first. After that the newest work comes first. The older notes describe earlier versions of the
same routines; some of their measurements are of the HTTP server on the `api` branch, and some of the files and tools they name are gone.

## What did not work

Ideas that were tried and measured, or that cannot work. **Please read this before you suggest an improvement.** "Slots" are recordings
from a KiwiSDR; gained and lost are messages, against the version of that time.

Where the time goes, in busy slots at depth 3 with `--extra-deep` (version 1.4.7, AVX2, one thread):

| Part | Share |
|---|---|
| Error correction, second stage (`osd`) | 34% |
| Channel tracker: all runs through the symbols (`track`) | 21% |
| Error correction, first stage (`bp`) | 12% |
| Subtraction of signals, without its Fourier transforms | 12% |
| Channel tracker: likelihoods (`track_prepare`) | 6% |
| Fourier transforms, all together | 4% |
| Synchronisation: `sync_power`, `sync_bins` | 3% |
| Everything else | 8% |

### Speed

- **Sharing the sums of the three sync patterns in `sync_bins`.** Not possible: the patterns are 144 steps apart, but the search covers 125
  lags. All 375 sums are different.
- **Ending the search in `osd` early** when the smallest possible weight of the flipped bits is too large. That could skip 12 to 21% of the
  pairs, in a small part of the routine. Most candidates are noise, and for noise the best distance is large.
- **Smaller tables in `osd` for the weight of the parity bits:** 21 tables of 16 instead of 11 of 256 take 16.3 instead of 15.8 us per call, and
  no table at all 18.7 us. The output is the same.
- **A sort for just the 174 values in `osd`,** 3 passes of 11 bits: 16.8 instead of 15.8 us per call.
- **No `osd` in the last round of the second tries.** These runs take a fifth of its time, but without them 3 messages are lost in the 54
  recordings, 27 in 149 slots and 49 in 240 synthetic recordings.
- **The tracker's soft bits before `osd` runs on those of single symbols:** the tracker's decode only 2% of the candidates that get there, so
  it would save next to nothing.
- **Giving up even earlier** than [now](#giving-up-early). The limits of 1.4.8 (0 for the tracker, 15 for single symbols, 45 for 2 or 3) had been set
  with 81 recordings, which was too few: they lost 5 real messages in 1,139 slots. Any limit for the soft bits of 1, 2 or 3 symbols that saves
  time loses messages, so they have none. No further rounds of the tracker after a poor first one, but one that still gets `osd`: 0.7%.
- **Counting the failed checks in `bp` without a loop:** no measurable gain.
- **Min-sum in `bp`** in place of the exact rule (times 0.7): 10 to 16% slower with AVX2, not faster, because it needs about twice as many rounds. It finds a little more
  in slots (40 gained, 19 lost) and less in synthetic signals (49 gained, 67 lost of 10,126).
- **Layered `bp`,** in 8 checks at a time without a common bit: 6% slower and nothing found (27 gained, 24 lost in 95 slots). The rounds are not fewer: most candidates
  are noise, and `bp` gives up on them after a fixed number of rounds without gain.
- **Clearing only the places in the table of `osd` (`head`) that were used:** 2% slower than clearing all of it, because that is about 4,000 single writes, and the other
  1,024 wide ones. Since 1.6.0 it is not cleared at all in most calls.
- **Remembering how much a candidate promised** and skipping hopeless ones in the later stages: nothing, the other rules already skip them. Leaving out their second tries: 1%
  with a limit that loses nothing.
- **A narrower band for `kiwi-sdr-skimmer`,** which searches 200 to 4000 Hz, but receives only 300 to 2700 Hz. With 200 to 3000 Hz a candidate's strength is
  compared with fewer empty bins, which acts like a higher threshold: 15% faster, but 4 gained and 32 lost in 95 slots. With the threshold 8% lower 8% faster, 4 gained and 19 lost.
  With the wide band and only the candidates above 2900 Hz skipped nothing gets lost, but nothing is saved either.
- **Testing 4 pairs at once in `osd`** with AVX2: 2.6% slower. The processor counts bits in single words just as fast.
- **Packing the tracker's memory** (`fwd`, 97 instead of 243 KB, without sync symbols and unused levels): no difference, also without AVX2. What is not used is not
  read either. In a simulation with the cache sizes of a Raspberry Pi 5 it saves 7% of the accesses that miss the second-level cache, which should be worth 1 to 2%
  of the time at most.
- **One model of the tracker at a time,** forward and at once backward, in 11 KB of memory: 1 to 2% slower, because models that later turn out to be unlikely have made
  the way back for nothing. With the Raspberry Pi's cache sizes it saves few more misses than packing, for 2% more instructions.
- **No sums over the tones for groups of models that are out already:** 0.2%.
- **Keeping the sums over the tones and the run of the first model** in the tracker for its next call: 0.7%.
- **Sliding windows instead of lane permutations** in the tracker (`wander`): no faster, probably because the processor has to wait for values
  that were just written.
- **Updating the spectra only where a signal was subtracted,** and a recursive filter in `band_power`: not tried. All Fourier transforms take
  4% and that filter 1%, so there is little to gain.
- **Rejecting candidates by a phase rotation** instead of the second downsampling: would save about 3%, and wrongly rejects 1 candidate in
  48,000.
- **Subtracting signals that are 100 Hz apart side by side:** no faster on 2 cores (more memory traffic, uneven tasks). It may pay off on
  more cores.
- **Letting idle threads spin before they sleep:** no difference.

### Finding more: the tracker

- **Other amplitudes for the fading signal** in place of the medians of three equally likely parts: with the mean power of each part 11 gained
  and 13 lost in 149 slots and the 54 recordings.
- **Interference also on the tone of the signal itself,** not only on the other seven: 5 gained, 21 lost.
- **An exact model of a fading gain:** much slower, not better.
- **Measuring the noise of each tone again** with what the error correction has learnt: nothing.
- **A third round of feedback** from the error correction: nothing.
- **Taking out a frequency drift** of 0.5 to 3 Hz before the tracker, in up to 8 tries for a signal that does not decode: 7 more messages in 48 slots (0.3%), nothing lost,
  but 53% more time. With the 2 most promising ones, by the power of the sync symbols: 2 more for 16%. In synthetic signals with up to 2 Hz of drift 12 more of 720.
  A fit to the phases of the sync symbols cannot work: the three groups are 5.76 s apart, so 0.17 Hz is already a whole turn between them.

### Finding more: search and soft bits

- **A lower threshold for candidates,** 1.1 instead of 1.3: 1 more message in the 54 recordings, 3 more in 149 slots, 11 more in 240 synthetic
  recordings, nothing lost. It takes 16% longer, so it is left out. It also shows how little a better search could bring.
- **A third start time for each frequency:** 0.2% more, 3 to 8% longer.
- **The usual strength of a candidate in pieces of the band** instead of one value for all: 16% faster, but 4 gained and 30 lost. The strength is already measured against
  the neighbouring tones.
- **Letting the last stage try again what only the tracker has rejected.** Such candidates are recorded as if they had no sync symbols (`TRY_SYNC_FAIL`), so the last stage
  without the tracker skips them if nothing has changed near them. That is not what was meant, but trying them again changes no message in 166 slots, 720
  synthetic recordings and the 54 test recordings. It takes no more time in busy slots, where nearly everything has changed anyway, and 3 to 9% more in quiet ones.
- **What WSJT-X 3.0.2 does,** at depth 2 without the tracker, in noise and with 0.5 Hz fading: together 0.19 and 0.35 dB. That is a squared
  metric after the first pass (0.05 and 0.20), a fifth set of soft bits, the strongest of the others (0.08 and 0.11), more attempts of the
  second stage of the error correction (0.09 and 0.06), and a wider time search (nothing).
- **Adding up all tone patterns** instead of taking the best: 0.02 and 0.34 dB. The tracker brings more than all of these.
- **Feeding what the error correction has learnt back into the soft bits of 2 and 3 symbols:** finds less than the second try, for more time.
- **The average of the soft bits:** almost nothing.
- **Weaker messages in belief propagation,** multiplied by 0.8. The rounds then converge sooner, and the soft bits for `osd` differ, so other messages are found. In
  all decoding it gains and loses the same (24 and 24 in 95 slots) and saves 6 to 8%; only in the second tries it gained 202 and lost 52 in 285 slots. Used only in
  the steps that are new in 1.6.0, where nothing old can get lost: 8 gained, 5 lost in 95 slots.
- **The harder error correction of depth 3 also for its second tries:** 10% more time, less than 1% more signals.

### Finding more: subtraction

- **A filter length chosen for each signal,** from 0.1 to 0.7 s, by the least expected error. In synthetic signals it finds 6% more next to
  strong ones, but in the shifted recordings it gained 12 and lost 42 messages: it takes a weak station close by for fading.
- **Subtracting twice with the same filter,** which follows changes better: less than that.
- **Fitting all decoded signals once more** to what is left after the subtraction: slightly worse. A [fit of all together](#overlapping-stations-together-version-16) is better.
- **Giving less weight to symbols where something is left** after that fit, as another station may be there: 42 gained, 60 lost in 71 slots.
- **The longer filter in place of the normal one:** 33 gained, 75 lost. So it has [a stage of its own](#a-longer-filter-for-the-subtraction-nfilt_long).
- **The longer filter only near the signals found:** hardly faster, and finds less than half as much.

- **Finding the exact start of a signal right when it is found,** not at the next subtraction: saves a little, but changes what the older stages see. 2 gained, 6 lost in 46 slots.
- **Repeating the last stage** when it has found something: 6 more messages in 141 slots (0.1%) for 5% more time.
- **More damping in the joint fit:** 0.003 to 0.02 are equal. 0.1 already loses more than it gains, because it makes all amplitudes too small. Its filter
  may have 2400 to 5600 samples instead of 4000, with nearly the same result.

### False messages

- **A limit that depends on the number of attempts.** The check of a message is already a test of its likelihood against that of a random one (`believable` in
  `ft8b.c`). 6,200 attempts instead of 100 would raise the limit by ln 62, about 4. But false messages do not lie just above the limit: in 142 slots all 14 checked
  messages of rare kinds that lie below 5 are false, while ordinary ones are real at every level.
- **A looser limit for ordinary messages.** The check costs some real ones: in 142 slots with 6,415 messages about 11 that never appear, whose evidence is spoilt by another
  station on top. With 40 instead of 10 (`TRK_CHECK_SLACK`) 285 slots gain 20 confirmed messages and lose 1, but also get 3 false ones. So it stays.

### Expected messages

- **Expecting a report from a station that calls another one for the first time,** each number from -26 to +24 dB: in 240 slots 37 more messages, about 25 of them
  probably false, for 1 s more per slot.
- **Not looking for a station that was just heard in the other half of the minute:** in 2,693 slots 3 messages less, no false one less that could be seen, and no time saved. Only 1 in 1,000
  of the expected messages is in the wrong half anyway.
- **Showing old messages again when little speaks for them,** as Decodium 4 does. In 240 slots it shows 3,798 messages that express8c 1.7.0 does not have. 85% of them leave no trace in
  the recording, and in a third of the cases the station was sending something else at that time.
- **The phase of the signal from its three groups of sync symbols** (Decodium 4): in 30 slots nothing gained there.

### Everything equally strong

Variants of [the last stages of version 1.8](#everything-equally-strong-version-18), in 300 to 600 slots:

- **Only each Hz of the band equally strong, and not each moment:** a third of the gain.
- **Only each moment, and not each Hz:** about a tenth less.
- **Larger pieces,** 100 to 200 Hz wide: 20 to 25% less. Frames of 43 or 171 ms instead of 85 ms: about 10% less.
- **The second of the stages without the tracker:** a tenth less.
- **Only candidates with a higher `sync`** in these stages, to save time: with 1.5 instead of 1.3 it loses 0.4% of all messages and saves 4% of the time, with 2.2 it loses 2.5%.
- **More starting times for each frequency,** up to 4 instead of 2: some 50 more messages in 600 slots, and much slower.
- **Each candidate also from 8 places around it,** 1.8 Hz and 50 ms away: 100 more messages in 123 slots, at least 5 of them false, for 3 s per slot.

### Known, and on purpose

- The time refinement at depth 2 measures [the wrong part of the spectrum](#found-not-changed-refine-dt-power-measured-over-the-wrong-span).
  The corrected one finds more on balance, but loses messages that the other finds, so depth 3 and `--extra-deep` use it in addition.

### Not tried yet

- Choosing codewords by their checksum in `osd`. It would probably bring more false messages.
- Weighing several triples at once in `osd` with SIMD. The 11 look-ups of each one would need slow gather instructions.
- Limits of the check for VHF contests, where the "rare" messages are normal.
- Decoding with a known sender: a station that was heard before and is missing now, calling one that was not heard. Its callsign is 29 of the 77 bits. In 240 slots there
  are about 65 such messages (0.4%). False ones would need a strict limit.

### Small errors that were found

None of them changes a message in the tests.

- `gen_ft8_wrapper.c` checked `samples` instead of `*samples` after `malloc`. Corrected in 1.6.0.
- `track_and_decode` would have read `known` before it was set if belief propagation found a codeword before round 6 with more than 36 corrected bits. Corrected in 1.6.0.
- `express8c_decode_c` printed at most 128 messages, `kiwi-sdr-skimmer` 200. Since 1.6.0 both 200. The busiest slot so far had fewer than 100.
- The printed SNR is wrong for a receiver with a narrow filter, because the baseline is one smooth curve from 200 to 4000 Hz, which cannot follow the step at the end of the
  filter. For synthetic signals sent through the passband of a KiwiSDR it is 4 to 6 dB too low in the middle and up to 20 dB too high near the ends. A baseline
  in 20 pieces would be 1 dB off from 600 to 2600 Hz. The SNR is left as it is for now.

### How far the tests go

| Data | Used for choosing settings? |
|---|---|
| 54 test recordings, synthetic signals | Yes |
| 861 slots from KiwiSDR receivers | Yes, for the limits of [giving up early](#giving-up-early) |
| 278 slots of a later run | No, for those limits. Partly for version 1.6.0 |
| 509 of these 1,139 slots | Not for version 1.6.0 |

All of these slots are from 40 m, from one afternoon and evening and only 9 receivers.

Later runs, against 1.5.0. None of them was used for choosing a setting of version 1.6.0:

| Data | 1.5.0 | 1.6.0 | New | Lost |
|---|---|---|---|---|
| 3,154 slots, 40 and 80 m, evening and night | 73,727 | 75,093 | 1,377 | 11 |
| 2,453 slots from 14 receivers, nearly all on 20 m, by day | 90,087 | 92,128 | 2,073 | 32 |

Of the 2,073 new ones 1,967 have a sender that is also in another slot. Other seasons are not covered.

**No false message in 5,000 recordings of noise** (version 1.6.0) means fewer than 0.06% of the recordings, with 95% confidence (3/5000). The error correction runs only about 45 times there, but
9,000 times in a busy slot, where false messages are more likely.

**Next to a stronger station.** Share of stations with -21 dB that are found, without fading, 384 for each value. Alone it is 98%. At -18 dB it is 97% or more everywhere, but
92% at 3 Hz with equal strength:

| Stronger by | 3 Hz away | 5 Hz | 8 Hz | 12 Hz | 25 Hz |
|---|---|---|---|---|---|
| 0 dB | 61% | 74% | 85% | 90% | 96% |
| 10 dB | 89% | 96% | 95% | 97% | 97% |
| 20 dB | 90% | 97% | 97% | 98% | 97% |
| 30 dB | 79% | 89% | 93% | 94% | 95% |

## Everything equally strong, version 1.8

A short, strong burst from another station, such as a carrier or one that starts late, covers only a few symbols of a signal. But it is most of the sums that the decoder makes, so even
strong signals were missed. Strength in decibels does not have that problem. Another loss was at the edges of a receiver's filter. There the noise
is not the same for all 8 tones: at 220 to 240 Hz more than half of the messages were missed.

So the last two stages of `--extra-deep` hear another recording. When everything found is subtracted:

1. `limit.c` transforms frames of 85 ms, divides each bin by the amplitude of its surroundings, and puts the frames together again. The surroundings are 35 Hz by 0.17 s
   in the first of the two stages, and 12 Hz by 0.34 s in the second. They find different messages. What is found is subtracted from the real recording, and not from this one.
2. `sync8.c` divides each Hz of the band by its mean, as far as it is not more than 30 dB below the stronger parts.
3. The decoder looks for candidates as always, with the tracker. It may assume that the message is a `CQ`, which saves it 32 bits.

The search for [expected messages](#expected-messages-version-17) uses the same: first this recording, and then the plain one for the stations that are still missing.

| 2,693 slots, depth 3 with `--extra-deep` | Version 1.7.1 | Version 1.8 |
|---|---|---|
| All messages | 118,155 | 132,457 |
| Expected messages among them | 15,874 | 18,504 |

**Lost:** 117 messages. 113 were expected ones, and the other four look false, such as `7L0JRL CQ_KILE GO33`. All earlier stages are the same, so they find the same.

**False ones:** in 600 slots played backwards these stages found nothing, and in 1,000 recordings of noise neither. Of their new messages 96% are from
stations that were also heard in slots nearby, of the others 98%. With the memory of other nights and bands the search for expected messages accepts 7 texts in 600 slots, and 5 before.

**Time:** 31% more on average over 100 slots, 44% more in busy ones. Making the recording equally strong takes only 2 ms, the rest is for the many candidates that appear.

## Expected messages, version 1.7

A decoder needs a signal strong enough to tell all 91 bits of a message. If the message is known, one question is left: is it there? That needs much less
signal, because all 79 tones are known, so their amplitudes can be added over many symbols. `memory.c` uses this in programs that decode
one slot after another. It runs when all stages are done and everything found is subtracted, and only adds messages.

**Who is looked for:** every station that was heard at this time of the minute in the last 8 slots, and not now. In a busy slot that is about 40. It
looks at its last frequency, up to 2 Hz and 20 ms beside it, and on the frequency of its partner. Of 79,444 messages from stations that had been heard
in the 2 minutes before, 94% came from within 2 Hz, 5% from more than 10 Hz away, and more than a quarter of those from the partner's frequency.

**With which texts:** its earlier ones, the next steps of its contacts, `CQ` with its locator, and [calls to other stations](#calls-to-other-stations-version-171). For a station that nobody has called that is about 4 texts, for a DX station with many callers
hundreds. A station that repeats its report sends another number in 11% of the cases, so all numbers are tried.

**The test.** The amplitudes of the expected tones, each divided by the noise around it, are added over 1, 2, 4 and 8 symbols and then squared. All four sums count, as
nobody knows how fast the channel changes. The same sums for 64 random messages at the same place tell what chance gives. The
result is a number of standard deviations. Random messages never get above 5; most of those that are really there have 7 to 25. The limits:

| | All data symbols | The second half alone |
|---|---|---|
| Most texts | 6 | 4 |
| Reports, of which there are 51, and calls to other stations | 7 | 5.5 |

The second half of a signal is only parity and checksum, so it differs for each text. Without the second limit a station that sends another text to the same
partner would pass, because the first half of both is nearly the same.

| Version 1.7.0, depth 3, `--extra-deep` | Slots | Decoder | Expected on top |
|---|---|---|---|
| Used for choosing the limits | 600 | 25,737 | 3,884 (15.1%) |
| Fresh | 1,853 | 66,389 | 9,830 (14.8%) |

**False messages,** in the 600 slots:

- *Stations that are not there.* With the memory of another band and night it accepted 15 messages. 10 of them were `CQ KF8FXK EN91`, who really was
  calling on that frequency both times. So 5 are false.
- *Stations that send something else.* 19,447 stations that the decoder had read were looked for in the audio as received. 11,237 times the right text was found, 5 times a wrong one,
  8,205 times nothing, mostly because the station had sent something unexpected.

**Its own finds go into the memory,** which brings a fifth more. A station that is gone is not found again, whatever the memory says.

**Time:** 0.13 s per slot on a PC with one thread, 7% of the decoding time. A first look at every second frequency and time against 16 random messages sorts out
places without a signal, which are most of them. No message got lost by that.

**Not done:** reports beyond -26 and +24 dB. Of 26,198 reports 0.2% are outside; with -30 to +30 two of 46 new finds were above +24 and probably false. Stations that move elsewhere than to their
partner, or that were called but never heard, would have to be looked for in the whole band.

### Calls to other stations, version 1.7.1

A station sends in one half of the minute and listens in the other. So one that is missing may be calling a station that has called `CQ`, or has ended a contact, in one of the last two slots of the
other half. If its locator is known, the whole text is known: `RC9WC IK4LZH JN54`. The locators are kept for as long as the program runs, also when the receiver changes.

| 2,693 slots, depth 3 with `--extra-deep` | Expected messages | Of these calls to other stations |
|---|---|---|
| Version 1.7.0 | 14,883 | |
| Calls after `CQ`, limits 6 and 4 | 15,589 | 470 |
| Also after the end of a contact | 15,833 | 638 |
| Also with locators from before the last 2 minutes | 16,089 | 800 |
| The same with the limits 7 and 5.5 (version 1.7.1) | 15,874 | 648 |

Each call that is found also brings later messages of the same station: 1,009 messages are new and 18 are gone, which were weaker in the comparison than one of the new texts.

**Why the stricter limits.** The same stations were compared with callers from 8 to 10 minutes before, who should not fit any more. With the limits 6 and 4, 121 of these texts
passed and 23 of them were confirmed by other messages, so about 15% of the finds would be false. With 7 and 5.5, 42 passed and 20 were confirmed.
That is nearly the share of the true finds (53%), so most of these stations really were still calling. At most 5% are false. Of the true finds 23% are followed by an answer of the other station, of the older
expected messages 12%.

**Time:** 0.016 s more per slot.

## Overlapping stations together, version 1.6

To subtract a signal, its amplitude and phase are measured with a low-pass filter over 1/3 s (`subtractft8.c`). Two stations closer than 50 Hz leak into each
other's filter: both come out wrong, and what is left of them covers weaker ones. A busy slot has about 40 stations and 23 such pairs.

**All amplitudes at once** (`subtract_together`). What the filter gives for station k is its own amplitude and a share of each of the others:

    F(x c_k*) = a_k + sum over l of a_l G_kl,     G_kl = F(c_l c_k*)

x is the recording, c_k the transmission of station k with amplitude 1, F the filter. G is known from the messages. So at every point of time there are as many equations as
unknown amplitudes. 15 rounds of Gauss-Seidel solve them: each amplitude from the newest values of the others. G is smooth, so one sample in 16 and one point in 64 samples are
enough. All of it takes about as long as subtracting the stations one by one twice.

**Nothing old may get lost.** In a prototype the new subtraction replaced the old one: 352 messages gained, 60 lost in 285 slots. Every change in what is left changes what is
found next. So the older stages stay as they were, and the new subtraction has a last stage of its own. The other two novelties below work in all stages with the tracker,
but what only they find waits for the last stage before it is subtracted (`ft8b_result.extra`).

- **Both kinds of interference at once.** `try_with_interference` tries [single tones that are hit, then different noise in each tone](#other-stations-in-the-way-try_with_interference-in-csrcft8bc).
  If all else has failed, it now tries both together.
- **A noise level in pieces.** A signal with few good sync symbols is rejected if its SNR is below -24 dB. The usual noise baseline is one smooth curve, which is too high near the
  ends of a receiver's filter, and that hit real signals. Now such a signal may also pass with a second baseline, straight lines between the quiet bins of 10 parts of
  the band (`baseline.c`). The printed SNR does not change.

**Savings,** which pay for a good part of that. None of them lost a message in the tests, except the 6 below:

| | Time |
|---|---|
| Beyond depth 2, a candidate that has failed is only tried again if its band has changed by more than 1e-4 of its energy, not 1e-8. Every stage subtracts anew and in another way, so all bands change a little. In the last stage the limit is 1e-2 | -12% |
| The soft bits of 1, 2 and 3 symbols are not tried where the tracker's promise less than 45, and those of 1 symbol get no `osd` | -5% |
| `osd` tries only the first of its three sets of soft bits if they promise less than 12. In 163 slots the other two never found anything below 20 | -2% |
| The second pass of a stage does not repeat the two sets that the first one has tried on the same data | -3% |
| `osd` counts on in its table of pairs from call to call instead of clearing it, and forms the first word of a triple only when it is needed. Same output | -1% |

| Depth 3, `--extra-deep`, 1,139 busy slots | 1.5.0 | 1.6.0 |
|---|---|---|
| Messages | 51,231 | 52,388 |
| New, against 1.5.0 | | 1,163 |
| Of these with a sender that is also in another slot | | 1,123 |
| Lost, against 1.5.0 | | 6 |

In the 509 of these slots that had no part in any choice for this version, 531 are new and 5 lost.
At least two of the new ones are false: `0S7IIU UL6UNM R 579 4754` and `A/WBMWYPAF <...> RR73`. In 600 synthetic recordings with 9,194 signals it decodes 7,571 instead of 7,561, with
one false message in both versions. 5,000 recordings of noise gave none.

| Time, 1 thread | 1.5.0 | 1.6.0 |
|---|---|---|
| 54 recordings, depth 2, `--extra-deep` | 112 ms | 126 ms |
| 54 recordings, depth 3, `--extra-deep` | 203 ms | 207 ms |
| 38 busy slots, depth 3, `--extra-deep`, whole program | 1118 ms | 1232 ms |
| 19 busy slots, the same without AVX2 | 1857 ms | 2113 ms |

Depth 1 to 3 without the option give the same output as before.

## Extra deep decoding, version 1.4

`--extra-deep` finds more; everything else gives the same output as version 1.3.0, byte for byte. This is all it does now:

1. **Depth 2, complete.** Three stages with a second try, see [below](#keep-everything-and-a-second-try). Its messages stay.
2. **The channel tracker on what is left.** All signals found so far are subtracted from the recording as it was received, with the
   corrected time refinement. Then the search runs again with a lower threshold, and [the tracker](#the-channel-tracker-csrctrack_implh)
   looks at each candidate. If it sees a signal, but the error correction fails, more attempts follow until one decodes:
   - what the error correction has learnt goes back into the tracker, twice;
   - **new:** as if single tones were hit by another station;
   - **new:** with the noise of each tone measured by itself;
   - a second try a little beside the best time and frequency.
3. **New: the same once more with a longer filter for the subtraction.** This finds stations that are almost on top of a stronger one.

4. **Depth 3 on what is still left, since 1.4.4.** Only at depth 3. The tracker misses a few signals that the soft bits of depth 3 decode. In
   1,788 slots from a KiwiSDR there were 43 such messages, some of them strong; now there is one, and it is false. It takes about 12% more time.

At depth 3 the steps 2 and 3 also use harder error correction and more second tries. Each step only adds messages.

### Other stations in the way (`try_with_interference` in `csrc/ft8b.c`)

The tracker takes the noise to be the same in all 8 tones. In a busy band it is not: a neighbour, or what is left of it after the
subtraction, hits some tones in some symbols. The tracker then takes such a tone for strong evidence.

- **Tones that are hit.** 5% of the tones may have 5 times the usual noise. A tone much stronger than the signal can be then says
  little.
- **Noise of each tone.** It is the mean of the weakest 70% of its powers, as the signal is in each tone only now and then.

Both are used only for a signal that did not decode as before. In place of the normal way they lose as much as they gain, or more.

### A longer filter for the subtraction (`NFILT_LONG`)

To subtract a signal, its amplitude and phase are measured with a low-pass filter over 1/3 s. If a second station is only 3 to 5 Hz
away and starts at the same time, their sync tones coincide. The filter takes the weak one for a change of the strong one and removes
it, too. A filter over 0.8 s is too narrow for that, and leaves it in place.

- In place of the shorter filter it loses more than it gains: 33 gained and 75 lost in 702 shifted recordings. So it runs in a stage of
  its own, which starts from the recording as it was received.
- The start times of the signals are known from the stage before, which saves a quarter of the time of this one.
- An example from the test recordings: `F4TNK 9H2LB RR73`, 4.3 Hz beside a signal that is 11 dB stronger. The recordings 15 s
  before and after it have the messages of the same contact that belong before and after this one.

### Results of version 1.4

| Messages in the 54 test recordings | 1.2.0 | 1.2.1 | 1.3.0 | 1.4.0 | 1.4.1 | 1.4.2 | 1.4.3 | 1.4.4 | 1.4.5 | 1.4.6 | 1.4.7 | 1.4.8 | 1.4.9 | 1.5.0 | 1.6.0 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Depth 1 | 343 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 | 353 |
| Depth 2 | 403 | 417 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 | 430 |
| Depth 3 | 415 | 429 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 | 447 |
| Depth 2, `--extra-deep` | 444 | 458 | 481 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 490 | 491 |
| Depth 3, `--extra-deep` | 448 | 464 | 494 | 500 | 501 | 501 | 501 | 502 | 502 | 502 | 502 | 502 | 502 | 502 | 503 |

1.4.1 changes one thing: if the error correction returns a codeword with more than 36 errors, which is never taken for a message, what
it has learnt goes back into the tracker, as after any other failure. Up to 1.4.0 that attempt ended there. In the 702 shifted
recordings this finds 3 more messages at depth 3 and loses none.

In other recordings, with 1.4.0:

| `--extra-deep` | 1.3.0 | 1.4.0 | Gained | Lost |
|---|---|---|---|---|
| The 54 recordings at 13 time shifts, depth 2 | 6226 | 6341 | 115 | 0 |
| The same at depth 3 | 6365 | 6455 | 90 | 0 |
| 33,974 synthetic signals, depth 2 | 27,020 | 27,238 | 218 | 0 |
| The same at depth 3 | 27,528 | 27,702 | 174 | 0 |

- Weak signals 2 to 7 Hz beside a stronger one gain most, about 16%. This case is not in the synthetic signals above.
- False decodes in the 2,450 synthetic recordings: 16 at depth 2 and 17 at depth 3; both had 12 in 1.3.0. None in 3,000 recordings of noise.
- It takes about 1.5 times as long as in 1.3.0: about 144 ms at depth 2 and 229 ms at depth 3 per recording with 1 thread.
- 1, 3 and 4 threads, with and without AVX2, Linux, Windows and ARM: the same output.
- The new settings were chosen with these recordings in view, so other recordings may gain a little less.

### False free texts

Noise or a damaged signal can lead the error correction to a wrong message, and one in 2^14 of those passes the checksum. Most wrong
messages have impossible fields or callsigns, but any random bits are a valid free text (or telemetry), such as `4B+HUILPVLMHG`. The check
that a message has to explain the recording far better than a random one was used only for what depth 3 or a second try finds. Since 1.4.1 it
is also used for every free text with more than 24 corrected bits, with a stricter limit. Version 1.4.4 [goes further](#more-kinds-of-false-messages).

- It rejects 89% of 15,375 wrong results of the error correction in the 54 recordings; those fail the checksum, but are otherwise the same.
- It loses none of 5,781 real free texts at depth 2 and 6,006 at depth 3. They were weak signals in noise, and in the 54 recordings, partly on
  top of other stations or cut off at the start.
- Used for messages with callsigns, too, it would lose real ones, for example `EA8AIN G4TCI IO81`.
- With the tracker of `--extra-deep` the limit stayed as it was: with a stricter one, 23 of 7,163 real free texts were lost.

### False messages with `/P`, `/R` or `R`

In a standard message `/P`, `/R` and the `R` before a locator are one bit each, so about three quarters of all random standard messages have
`/R` at a callsign, `/P` at both callsigns, or `R` with a locator, such as `TH0UGZ KL0KTJ/R KC39`. On shortwave, stations hardly send these.
Since 1.4.3 such a message with more than 16 corrected bits has to explain the recording clearly better than chance (`TRK_CHECK_LEAST_RARE`),
at every depth.

- In 1,354 slots of a KiwiSDR at depth 3 with `--extra-deep` it removes 13 of 23,204 messages, all of them false, and keeps the 8 real ones of
  these kinds. The false ones were at most 3.8 above chance, the real ones 12 to 67; the limit is 5.
- It rejects 97% of 27,598 wrong results of the error correction of these kinds.
- In 330 synthetic recordings with 2,633 signals of these kinds, about half of them between the stations of real recordings, it loses 15 of
  the 1,903 that were found.
- The 54 test recordings give the same messages as before.
- In VHF contests these messages are normal. There are no recordings of one in these tests, so the limits may need another look for that.

### More kinds of false messages

Other kinds of message are valid with almost any bits, too, and rare on shortwave. Since 1.4.4 the check includes them. All with more than 16
corrected bits have to explain the recording better than chance:

| Kind | Example of a false one | Limit |
|---|---|---|
| Contest messages: RTTY Roundup, EU VHF, Field Day | `7J5WFB BT1MEJ R 599 3189`, `<...> <...> 531872 RR65PW` | 5 above chance |
| A callsign of 11 characters | `CQ 98E6TVYNCR5` | 5 above chance |
| Free text and telemetry | `V/EV9GWRFXTHO` | 0 (`TRK_CHECK_LEAST_TEXT`) |

The first of the 11 characters of a random callsign is a blank in one of 38 cases, so nearly all of them are that long. Real ones are shorter: the
longest in the slots below was `OE100OEVSV`, with 10.

- In 1,788 slots from a KiwiSDR at depth 3 with `--extra-deep` it removes 31 of 41,900 messages, all of them false. One real message,
  `DG6YMK ON4JPV -02`, is missing as well: a false one 10 Hz beside it was subtracted before, and that happened to help.
- The real free texts there, such as `TNX 73 HNY`, were at least 16 above chance, and the false ones below it.
- In 330 synthetic recordings with 3,079 signals of these kinds and of similar ones it loses 13 of the 2,317 that were found: 10 of 868
  contest messages, 2 of 575 free texts, and one callsign of 11 characters.
- Callsigns with up to 10 characters and the messages of DXpeditions stay as they were, because real ones are common.
- Some programs put the blanks behind a short callsign instead of before it. Version 1.4.4 took such callsigns for long ones, and lost 3 of 8,197
  messages in 566 other slots: `CQ EK/RX3DPK` twice and `CQ HC1MD/2`. Since 1.4.5 a callsign counts as long only without a blank at either end.

## Keep everything, and a second try

Version 1.3 finds more at depth 2 and 3, with and without `--extra-deep`. Depth 1 is unchanged.

- **Second try.** The time and frequency of a candidate are where its 21 sync symbols fit best. Noise, fading or a
  neighbour moves that point a little, and the other 58 symbols then lose some strength. So a candidate that does not decode
  is demodulated again beside that point.
  - Depth 2: -5 and +5 ms with all four sets of soft bits, then -0.25 and +0.25 Hz with those from 2 and 3 symbols. Only
    candidates with at least 10 good sync symbols of 21 are tried again.
  - Depth 3: also -10 and +10 ms, and -0.5 and +0.5 Hz.
  - With the channel tracker: -5, +5 and -10 ms at depth 2, ten steps up to 15 ms and 0.5 Hz at depth 3, for every candidate
    in which the tracker sees a signal.
- **Keep.** Depth 3 and the tracker used to replace depth 2 from the first stage on. They found more, but now and then they missed a
  signal that depth 2 finds. Now all of depth 2 runs first, and its messages stay. Then those signals are subtracted from the
  recording as it was received, with the corrected time refinement, and depth 3 or the tracker runs in one more stage 50 on
  what is left.
- **Check.** More tries mean more chances for a false decode. So a message with more than 24 corrected bits that comes from a second
  try or from depth 3 has to explain the recording better than chance, as with the tracker before. That halves the false
  decodes and costs less than 0.1% of the messages.

The messages in the 54 recordings are in the [table above](#results-of-version-14).

| | Shifted, 1.2.1 | 1.3.0 | 1 thread, 1.2.1 | 1.3.0 |
|---|---|---|---|---|
| Depth 2 | 5377 | 5577 | 30 ms | 36 ms |
| Depth 3 | 5560 | 5820 | 66 ms | 87 ms |
| Depth 2, `--extra-deep` | 5888 | 6226 | 73 ms | 95 ms |
| Depth 3, `--extra-deep` | 5992 | 6365 | 143 ms | 146 ms |

- Shifted: the sum over the 54 recordings at 13 time shifts between -0.125 and 0.5 s. In all of them, depth 3 and `--extra-deep` find
  every message of depth 2, and depth 2 every message of depth 2 in 1.2.1.
- Depth 3 misses 1 message in the 54 recordings that it found in 1.2.1, and 17 in the shifted ones, for 19 and 277 new ones.

Synthetic signals, 34,027 in 2,450 recordings not used for tuning:

| | Decoded, 1.2.1 | Now | False, 1.2.1 | Now |
|---|---|---|---|---|
| Depth 2 | 22,461 | 23,535 | 3 | 4 |
| Depth 3 | 23,012 | 24,323 | 9 | 10 |

- With `--extra-deep` now: 27,017 at depth 2 and 27,499 at depth 3, with 6 and 8 false decodes.
- No signal that depth 2 finds is lost at depth 3 or with `--extra-deep`.
- In 6,000 recordings of noise there is no false decode at any setting.
- 1 and 4 threads, with and without AVX2, Linux, Windows and ARM: the same output.

## Strong signals that were missed

Version 1.2.1 finds more, with every option. The same recording, shifted by some tenths of a second, used to give other
messages, and even signals of +16 dB could be missing.

- The search gives each frequency (3.125 Hz apart) two values: how well the sync symbols fit at a start within 0.4 s of
  the nominal time, and at any other start. It then went through the frequencies in the order of the first value, but only through
  the best 1000. In the band from 200 to 4000 Hz there are 1217.
- A strong signal that starts more than 0.4 s off fits very badly at the nominal time, worse than noise does. So it could
  be among the 217 that were left out, although its second value was the best of all.
- Now all frequencies count. The limit is from WSJT-X: `MAXPRECAND` in its `sync8`, still there in version 3.0.2.

The messages in the 54 recordings are in the [table above](#results-of-version-14), 1.2.0 against 1.2.1.

| | Shifted, 1.2.0 | 1.2.1 | Time |
|---|---|---|---|
| Depth 1 | 4999 | 5268 | +4% |
| Depth 2 | 5823 | 6180 | +4% |
| Depth 3 | 6040 | 6387 | +5% |
| Depth 2, `--extra-deep` | 6377 | 6751 | +5% |
| Depth 3, `--extra-deep` | 6483 | 6869 | +5% |

- Shifted: the sum over 15 shifts between -0.125 and 1.5 s. Nothing is lost in the recordings as they are. In the shifted ones 7 to 12
  messages are lost for 277 to 393 gained; they are close to the limit.
- In 1,200 recordings of noise the number of false decodes stayed the same: 3 at depth 3, none with `--extra-deep`.
- What still depends on the shift are signals close to the limit, mostly next to much stronger ones.

## Giving up early

With `--extra-deep` at depth 3, the second stage of the error correction (`osd`) runs about 6,200 times for each busy slot, and finds a message in 13
of these runs. Since version 1.5.0 the soft bits of the tracker are looked at first (`decode174_91.c`):

- **What they promise** is their information, added up over all 174, less the fewest failed checks of the first stage. A bit that is certain
  counts 1, one that may be anything 0. A message needs 91.
- If that is below a limit, `osd` is left out, and after the first round the tracker gets no further ones.
- The limits keep clear of the lowest value with which a message was found in 861 busy slots from KiwiSDR receivers, with 35,000 messages:

| Soft bits of the tracker | Lowest with a message | Limit |
|---|---|---|
| First round, for `osd` | -8 | -15 |
| First round, for further rounds | 11 | 5 |
| Last round, for `osd` | 15 | 8 |

- In 278 other slots with 15,900 messages, which had no part in setting the limits, they lost nothing. That does not prove that they never will.
- Only the stages with the tracker have limits, so depth 1 to 3 without the option give the same output as before, byte for byte.
- Version 1.4.8 had higher limits, also for the soft bits of 1, 2 and 3 symbols, and [lost messages](#what-did-not-work).

**A shorter way for one model of the tracker** (`wander` in `csrc/track_impl.h`): in one of the 16 models the phase says next to nothing, so each
phase may follow any other. That took 15 turns for each symbol, a fifth of the work. Now it is a mean and one wave around the circle. The results
differ only in the last digits, but that can decide about a message at the limit, in either direction.

| Depth 3, `--extra-deep`, 1,139 busy slots | 1.4.9 | 1.4.8 | 1.5.0 |
|---|---|---|---|
| Messages | 51,230 | 51,226 | 51,231 |
| Lost, against 1.4.9 | | 7 | 2 |
| New, against 1.4.9 | | 3 | 3 |

| Time, 1 thread | 1.4.9 | 1.4.8 | 1.5.0 |
|---|---|---|---|
| 54 recordings, depth 2, `--extra-deep` | 128 ms | 112 ms | 112 ms |
| 54 recordings, depth 3, `--extra-deep` | 235 ms | 197 ms | 203 ms |
| 30 busy slots, depth 3, `--extra-deep`, whole program | 1454 ms | | 1332 ms |
| 10 busy slots, the same without AVX2 | 3104 ms | | 2651 ms |

Without AVX2 the gain is larger, 15 instead of 8%. That code works on 4 values at once, as on a Raspberry Pi. In the logs of a Raspberry Pi 5,
slots with 50 to 69 messages took about 2.5 s with 1.4.7 and 2.0 s with 1.4.8.

4,645 of 5,521 synthetic signals decoded with 1.4.9, and one less with 1.5.0. The number of false messages stayed the same.

## A shorter way to refine the time

Before a signal is subtracted, three start times are compared by the power that each leaves in the band of the signal. Depth 3 and
`--extra-deep` measured it with a Fourier transform of 90,000 points, of which they used about 940. Since version 1.4.6 a filter cuts out the
band first (`band_power` in `csrc/subtractft8.c`):

- The filter is a sum of 15 samples, 3 times over, moved to the middle of the band. Its output is needed only at every 15th sample, so
  12,000 points are enough.
- The bands that then land on the wanted one are weakened to less than 1/10,000. What the filter does to the wanted band is known, and
  undone.
- The three buffers are 156,000 values smaller each, which saves about 2 MB of memory.

The second stage of the error correction now also keeps its matrix by columns. A row is then added to the
others in 8 columns at a time.

| 54 recordings, 1 thread | 1.4.5 | 1.4.6 |
|---|---|---|
| Depth 2 | 35.1 ms | 33.8 ms |
| Depth 3 | 84.3 ms | 75.7 ms |
| Depth 2, `--extra-deep` | 139.7 ms | 128.2 ms |
| Depth 3, `--extra-deep` | 254.2 ms | 235.9 ms |

In 27 busy slots from a KiwiSDR the gains were 5%, 14%, 9% and 8%. All messages were the same as with 1.4.5 in the 54 recordings and 294 slots. In
two slots one quality figure changed slightly.

## Stored FFT plans

FFTW can split a transform into steps in many ways. Until version 1.1.2 it guessed which one is fastest. The best ones
are now in `csrc/fft_plans.h`. FFTW found them in a complete search (`FFTW_PATIENT`), which took from seconds to minutes; to
load them takes about 0.2 ms.

| Transform | Used for | Guessed, AVX | Stored plan, AVX | Stored plan, SSE2 |
|---|---|---|---|---|
| 1920 | spectra | 2.4 us | 1.5 us | 2.4 us |
| 3200 | each candidate | 5.4 us | 2.7 us | 4.4 us |
| 96000 | spectrum of the recording | 244 us | 140 us | 220 us |
| 45000 | time refinement | 127 us | 73 us | 111 us |
| 12000 | the same at depth 3 and with `--extra-deep` | 29 us | 13 us | 22 us |

- They made version 1.1.3 faster by 9 to 17%, and its output for the 54 recordings was that of 1.1.2, byte for byte.
- Corrected in 1.4.6: FFTW ignores a stored plan without a word if one of its routines does not fit the processor. With AVX that happened to the
  plan for 45000 points, so FFTW used its guess. Now there is a list for AVX and one for SSE2, each found on its own.
- The plans that earlier versions had for ARM never matched, so on the Raspberry Pi FFTW used its guess, too. Since 1.4.7 it has its own
  plans, see below.
- FFTW in the Windows release now uses AVX, too. Before 1.1.3, it had only SSE2, which takes 1.6 times as long.
- The times are from an Intel Xeon. On another processor a different plan might be faster still.

The plans for ARM were searched and measured on a Raspberry Pi 5:

| Transform | Guessed | Stored plan |
|---|---|---|
| 1920 | 12.0 us | 7.6 us |
| 3200 | 19.3 us | 13.6 us |
| 96000 | 1515 us | 700 us |
| 45000 | 549 us | 358 us |
| 12000 | 140 us | 69 us |

By these times all transforms of a busy slot together take 49 instead of 75 ms at depth 2, and 173 instead of 265 ms at depth 3 with
`--extra-deep`, shared by the threads. The rest of the work is not affected.

## Extra deep decoding, version 1.1

The option `--extra-deep` decodes weaker signals. This is how it began; [version 1.4](#extra-deep-decoding-version-14) has all that it does
now. Without it nothing changed: the output was the same for the 54 recordings at depth 1, 2 and 3, and with `--refine-fix`.

### The channel tracker (`csrc/track_impl.h`)

To tell the 8 tones of a symbol apart it helps to know the phase of the signal. The normal
decoder does not know it. It adds up tones over 2 or 3 symbols, within which the phase hardly
changes, and compares the sums. But the phase of an FT8 signal is continuous over all 79
symbols, and 21 of them are sync symbols with known tones.

- The path multiplies the signal by a gain: one of 3 amplitudes and 16 phases, which wander from
  symbol to symbol. The forward-backward algorithm gives the probability of each tone of each
  symbol, given all the other symbols.
- How fast the gain wanders is not known. So 16 models are run: steady with 11 frequency
  offsets, slow fading with 3, fast fading, and one in which the phase says next to nothing.
  Their results are averaged, each with the probability that it explains the recording.
- The same probability, against noise alone, tells if there is a signal at all. That rejects most
  false candidates early, so the threshold of the sync search can be lower (1.3).
- If the error correction fails, what it has learnt about the bits after 6 rounds goes back into
  the tracker as known probabilities of the tones, twice at most. Later rounds would be as good,
  but they are chaotic: rounding would change the messages.
- Next to strong signals the probabilities get below 1e-38, where processors are very slow. A
  constant power of 2 keeps the products above that, and gains below 1e-32 are left out. That
  saves 8% of the time, and the output is the same.
- A symbol with more than 2.2 times the usual noise was hit by a pulse, and counts less.
- A message with more than 24 corrected bits is dropped if it explains the recording much worse
  than a random message is expected to.
- The timing refinement before a subtraction measures the right part of the spectrum (see
  "corrected time refinement" below), at depth 2 as well.

### Results of version 1.1

Synthetic signals at depth 2, on new frames not used for tuning:

| | Now | `--extra-deep` | Gain |
|---|---|---|---|
| Plain noise | 46.5% | 66.6% | +1.2 dB |
| Slow fading | 73.3% | 81.0% | +1.1 dB |
| Fast fading | 72.7% | 78.6% | +0.8 dB |
| Drift up to ±2 Hz | 58.9% | 69.3% | +0.8 dB |
| Noise pulses | 69.8% | 79.1% | +1.3 dB |
| Next to a strong signal | 65.2% | 79.2% | – |
| Busy band | 69.1% | 75.3% | – |

"Now" is the decoder without the option. The percentages are the signals decoded, and the gain is
how much weaker a signal can be. Slow fading is 0.2 Hz and fast fading 1 Hz; a strong signal is 10
to 70 Hz away; a busy band has 15 to 39 signals.

- Signal by signal, over these and 140 very crowded recordings with 40 signals each: of 37,244
  signals 4,085 were gained and 36 lost.
- False decodes in these 2,550 recordings: 3 without and 9 with the option at depth 2, 9 and 13 at
  depth 3. In 6,000 recordings of noise: none.
- The 54 recordings: 403 to 444 messages at depth 2 and 415 to 448 at depth 3, none lost. Of the
  41 new ones at depth 2, 31 have a callsign that is also decoded in another recording.
- Time per recording with 4 threads: 20 to 46 ms at depth 2, 40 to 86 ms at depth 3.
- 1, 3 and 4 threads, with and without AVX2, Linux and Windows: the same output for all 54
  recordings.

## Two smaller changes

- A-priori decoding tries both ways to send `RR73`: as a locator, and as a report, as WSJT-X does
  from version 3.3 on.
- OSD: if there are not enough independent bits among the most reliable ones, which happens in 0.2%
  of the attempts, the distance of a codeword with one or two flipped bits is now right.

## New curve fit for the noise baseline

The noise baseline is a smooth curve through the quietest points of the spectrum, a
polynomial of 5 terms fitted by least squares. The fit that came with WSJT-X was replaced
by one written for this project (`csrc/fit_curve.c`). It uses polynomials that are
orthogonal over the points, so each term is found by itself and no equations have to be
solved.

- Against a solution in 113-bit arithmetic, for 1,500 random spectra, the largest error is
  0.0000000000003 dB; it was 0.00004 dB before.
- The output of the decoder is the same, to the last digit, for 54 recordings, 216 altered
  copies and 17 special cases (silence, clipping, cut files, crowded bands), at depth 1, 2
  and 3.
- The speed is the same.

## New sorting code

The decoder sorts values in three places: to find percentiles, to try the strongest
candidates first, and to order the bits of a codeword by reliability. The two sorts that
came with WSJT-X, one of them from a book whose license does not allow sharing its
source code, were replaced by one written for this project (`csrc/rank_floats.c`).

The old sort left equal values in an arbitrary order, the new one keeps them in their
original order. That matters for the reliability of bits, where equal values are common:
another order makes the error correction try other codewords. Checks against the version
before:

- 54 recordings, depth 1, 2 and 3, with and without `--refine-fix`: the same messages,
  SNR, times and frequencies. The sync strength (by up to 0.2) or quality (by up to 0.04)
  of one message differs in 3 recordings at depth 2 and in 2 at depth 3.
- 50,500 synthetic signals near the limit of what can be decoded: 35 gained, 32 lost,
  which is chance. False decodes: 10 before, 11 now.
- 216 altered copies of the recordings (shifted in time, with added noise): 1 gained and
  1 lost of 1,162 messages at depth 2, 1 gained and none lost of 1,194 at depth 3.

## Fourth pass: about 7 times faster

Time per recording, whole program, average of the 54 test recordings (2 cores,
AVX2):

| | before, 1 thread | now, 1 thread | before, 4 threads | now, 4 threads |
|---|---|---|---|---|
| depth 1 | 168 ms | 25 ms | 110 ms | 17 ms |
| depth 2 | 333 ms | 49 ms | 249 ms | 34 ms |
| depth 3 | 731 ms | 89 ms | 438 ms | 52 ms |
| 40 signals, depth 2 | | | 394 ms | 56 ms |
| 40 signals, depth 3 | | | 898 ms | 102 ms |

Peak memory is about the same (17 to 18 MB at depth 2 and 3). Without AVX2, depth 2
on one thread takes 58 ms.

### What was redundant

- **Repeated candidates.** After a pass only the decoded signals are subtracted, so
  most candidates of the next pass are far from any change and fail again in the
  same way: 59% of all candidates at depth 2. The decoder now keeps the spectrum of
  the previous pass and the energy of the change in every 1 Hz. A candidate that
  failed before is skipped if the changes in its own band since then stay under
  1e-8 of the band's energy (-80 dB). Of the measured repeats, 86% lie below
  that, most of them between 1e-13 and 1e-9 or exactly zero. (`state.c`)
  With a-priori information the last stage tries the candidates again, unless they had no
  sync, because the earlier stages do not use it. Versions before 1.1.1 skipped them.
- **Frequency correction done twice.** Each candidate's 2,812 samples were rotated
  by the found offset, then overwritten by a fresh downsampling.
- **Symbol spectra of rejected candidates.** 84% of candidates fail the check of the
  21 sync symbols. Those are now computed first, the 58 data symbols only after.
- **Triple patterns in OSD.** Each pattern of three flipped bits was found once from
  each of its bits. Adding the pairs to the hash table as the outer bit advances
  finds it once.
- **Stage 47** no longer repeats subtractions that stage 41 has already made.
- `ft8_a7` was set up on every call but could never run: it needs decodes from an
  earlier recording, and its table is empty on every call. Removed.

### What the mathematics allows

- **Subtraction.** The low-pass filter for a signal's amplitude passes only a few
  Hz, so its output is computed at 750 Hz instead of 12 kHz, exactly, from running
  totals: cos^2 = 1/2 + 1/2 cos, so the filter is three moving sums. Straight lines
  between the points are good to better than -80 dB. This replaces two
  180,000-point FFTs per signal. The transmitted phase comes from integrals of the
  pulse shape instead of 151,680 additions in a row. (`subtractft8.c`)
- **Bit metrics.** The best of 512 tone patterns with a bit set or clear is a
  maximum over marginals: one maximum per tone of each symbol serves all bits, and
  only those are square-rooted (18 square roots instead of 512).
- **Real FFTs** are complex FFTs of half the size plus a recombination. FFTW's
  quickly planned real transforms were 1.5 to 3 times slower than that, and planning
  them took milliseconds.
- **OSD** rejects a triple with 11 table look-ups. Only near-winners get the exact
  sum, in the original order, so its result is unchanged bit for bit.

### Precomputed once per process (`tables.c`)

Costas tones at all 11 trial frequencies, FFT twiddles, pulse integrals, filter
constants, the LDPC graph as edge lists, the generator matrix as packed columns,
and the CRC of every single message bit (the CRC is linear, so a check is a few
XORs).

### Memory access

- The sync search works on 64 bins at a time over all lags, and keeps only running
  maxima: the 600 KB correlation surface is gone, and it no longer jumps 5 KB per
  addition.
- The audio is followed by zeros in memory, so the 192,000-point transform reads it
  in place.

### Vectors and threads

The hot loops (`kernels_impl.h`) are written once and compiled twice, for AVX2 and
for any CPU, and chosen at start-up. Sums are kept in 8 lanes and fused
multiply-add is not used, so both give the same bits.

One pool of threads (`pool.c`) now covers all FFTs, the noise baseline, the sync
search, the candidates and the subtraction. About 2 of 35 ms per recording remain
serial. Callsign tables used to be updated by whichever thread finished first, so
`<...>` could be resolved or not depending on timing; they are now updated in
candidate order.

### Checks

- `regress.sh`, `regress3.sh`: every message, SNR, time, frequency and AP type is
  unchanged in all 54 recordings. The last digit of a sync strength or quality
  differs in 2 files at depth 2 and 3 files at depth 3.
- Paired synthetic test: the same frames decoded by the
  old and the new version, scored signal by signal.

| condition | signals | gained / lost | false decodes, old / new |
|---|---|---|---|
| 40 signals, 20 Hz apart, depth 2, -16 to -20 dB | 12,000 | 0 / 1 | 0 / 0 |
| the same, depth 3 | 12,000 | 0 / 0 | 2 / 2 |
| the same with 0.5 Hz fading, depth 3, -14 to -18 dB | 4,800 | 0 / 0 | 8 / 8 |
| 40 signals, depth 1, -8 to -18 dB | 4,800 | 0 / 0 | 0 / 0 |
| 10 signals, 100 Hz apart, depth 2, -19 to -22 dB | 2,400 | 0 / 0 | 0 / 0 |
| 10 signals, 1 Hz drift, depth 3, -20 to -22 dB | 1,800 | 0 / 0 | 0 / 0 |
| 50 signals, 10 Hz apart, depth 3, 0 and -10 dB | 3,000 | 0 / 0 | 0 / 0 |

  The one lost signal had a sync strength of 1.6, exactly at the threshold, and
  quality 0.14; rounding decides such a case. Skipping repeats was not the cause.
- OSD against a literal version, bit-identical; AVX2 against
  plain kernels, bit-identical.
- Every inner value with 1, 3 and 4 threads, with and without AVX2: bit-identical.
- Address, undefined-behaviour and thread sanitizers and valgrind: no errors.
  Silence, clipping, short, late and cut-off recordings decode as before.

## Option: corrected time refinement (`--refine-fix`)

Before a strong signal is subtracted, its timing is refined by comparing the power
left at three offsets. The original express8 measures that power in the wrong place
(see "Found, not changed" below). Measuring it correctly, as WSJT-X does, decodes
more signals on balance, but loses a few that the uncorrected version finds: on the
54 recordings at depth 3 it gained 5 and lost 1.

The option therefore does not replace anything. After the normal decode, the stages
that depend on the refinement run a second time with the correct measurement, and
only messages that were not found before are added. The first round computes the same
bits as without the option, so no signal can be lost. Candidates whose part of the
spectrum has not changed are skipped as usual, which keeps the second round short.
It is left out entirely if no signal would be refined.

Paired synthetic test against the decoder without the option:

| condition | signals | gained / lost | false decodes, without / with |
|---|---|---|---|
| 40 signals, 20 Hz apart, depth 3, -14 to -20 dB | 24,000 | 91 / 0 | 9 / 10 |
| the same with 0.5 Hz fading, -14 to -18 dB | 12,000 | 29 / 0 | 2 / 3 |
| 40 signals, 20 Hz apart, depth 2, -14 to -20 dB | 24,000 | 23 / 0 | 2 / 2 |
| 50 signals, 10 Hz apart, depth 3, 0 and -10 dB | 6,000 | 21 / 0 | 1 / 2 |
| 10 signals, 100 Hz apart, depth 3, -19 to -22 dB | 6,000 | 3 / 0 | 0 / 0 |

On the 54 recordings: 1 more message at depth 2, 5 more at depth 3. Time with 4
threads: depth 2 28 -> 38 ms per recording, depth 3 53 -> 76 ms, 40 crowded signals at
depth 3 96 -> 168 ms.

## First exact pass

**Named constants pass.** The dimensions of the FT8 protocol got names, so that the
same number is not repeated in array bounds and loops. All constants are now in
`ft8_constants.h`. Byte-exact.

**OSD hotspot optimization (the big one).** `osd174_91` was ~25% of runtime at
depth 2 and 36.7% at depth 3, dominated by `mrbencode91`'s generator-matrix
XORs. Two byte-exact levers were applied:

1. *Bit-packing* — each 174-bit generator column is packed into three
   `uint64_t` words, so an encode is 3 word-XORs per set bit instead of a
   ~174-byte XOR.
2. *GF(2) linearity* — `encode(m0 ^ mi) = encode(m0) ^ encode(mi)`. `c0 =
   encode(m0)` is precomputed once, so each reprocessing candidate is one
   packed column-XOR from a per-pattern base. Hamming weight and weighted
   distance are taken directly from packed words (popcount + ascending
   bit-scan, same accumulation order), so the full unpack happens only on an
   actual `dmin` improvement. The order-2 (npre2) candidate loop is likewise
   packed (apmask overlap = 3× AND+OR, weight = popcount).

All integer arithmetic, so the output is **bit-identical** to the
reference.

### Measured result (depth 3, single thread)

| | instructions (1 file) | wall-clock (8 files) |
|---|---|---|
| before | 20.0 B | 20.2 s |
| after  |  8.67 B | 11.1 s |

~1.82× faster at depth 3. Depth 2 is essentially unchanged because the OSD
reprocessing loops barely run there. `osd174_91` self-cost dropped from 76% to
43% of the depth-3 profile.

## Correctness / regression

Both gates compare the decoder byte-for-byte against the golden output of the
original `express8_decode_min`:

```
BIN=./express8c_decode_c ./regress.sh     # depth 2, 54 files  -> 54 PASS
BIN=./express8c_decode_c ./regress3.sh    # depth 3, 54 files  -> 54 PASS
```

## Second exact pass: OSD word arithmetic, early stop, sync8 tone sums

Three more changes, all bit-identical (proof below):

1. *OSD, rest of the GF(2) work on words.* The reliability-ordered generator
   is kept as packed rows, so the Gaussian elimination is 3 word-XORs per row
   instead of 174 byte-XORs, and a packed row doubles as the encode column (the
   byte transpose is gone). The order-1 parity patterns are XOR + popcount on
   words; the npre2 hash patterns are integers (`pattern(i1,i2) =
   pattern(i1) ^ pattern(i2)`), and the pair weight / apmask overlap tests are
   O(1). Popcount is inlined where x86-64 lacks `-mpopcnt` (the libgcc call
   alone was 2% of depth 3).
   The note above that the elimination is "under ~1-2%" holds only at `-O3`,
   where gcc vectorises the byte loop; `build_api.sh` compiles at `-O2`, and
   there that one loop was 11.7% of depth 2.
2. *OSD, early stop.* A test codeword's distance is a sum of |llr| terms,
   which are never negative, added in a fixed order. Rounding a float sum of
   non-negative terms never makes it smaller, so once the partial sum reaches
   the best distance so far the candidate cannot win (`dd < dmin` would reject
   it) and the sum stops. The kept terms and their order are unchanged, so
   every accepted distance has the same bits. Order-1 sums skip the zero terms
   only when every weight is finite (0*inf is NaN); otherwise they add every
   term as before.
3. *sync8, tone sums.* The 7-tone power sum at a time step depends on the bin
   and the time step, not on the lag, but was recomputed in the lag loop (up
   to 21 uses each). It is now tabulated once per bin, with the same additions
   in the same order.

### Measured result (single thread, busiest corpus file 241002_075830)

| build | depth | instructions before | after |
|---|---|---|---|
| `-O2` (`build_api.sh`) | 2 | 8.37 B | 5.27 B |
| `-O2` | 3 | 20.25 B | 10.49 B |
| `-O3` | 2 | 5.77 B | 4.82 B |
| `-O3` | 3 | 13.29 B | 9.84 B |

`osd174_91` alone: 3.57 B → 0.67 B at `-O2` depth 2, 12.15 B → 2.60 B at
`-O2` depth 3. Wall clock over all 54 files: `-O2` depth 2
33.7 → 19.2 s, depth 3 76.6 → 37.2 s; `-O3` depth 2 24.4 → 18.6 s, depth 3
53.9 → 35.9 s. API server (`build_api.sh`, `FT8_THREADS=4`, 2 cores), average
per `/api/analyze`: depth 2 0.405 → 0.245 s, depth 3 0.832 → 0.445 s.

### Proof of exactness

`regress.sh` and `regress3.sh` compare printed decodes, which would hide a
last-bit change in a soft value. A separate test program (no longer in this
branch) held the old and new `osd174_91` / `sync8`, ran both on every call and
compared all outputs bitwise, `dmin` included:

- corpus, depth 2: 19,888 OSD calls, 251 sync8 calls, 0 mismatches
- corpus, depth 3: 49,659 OSD calls, 257 sync8 calls, 0 mismatches
- random-input OSD fuzz (ndeep 0..5, apriori masks, ties, zeros, inf/NaN):
  20,460 calls, 0 mismatches

Also: `regress.sh` / `regress3.sh` 54/54 at `-O2`, `-O3` and `FT8_THREADS=4`;
108 `/api/analyze` responses byte-identical between old and new servers.

## Third exact pass: memory, initialisation, copies, and a leak

An audit of every array allocation (valgrind DHAT) and every initialisation
site in the decode path. All changes are bit-identical (proof below).

| Change | Before | After |
|---|---|---|
| `four2a`: FFT in place on the caller's array when its SIMD alignment matches the planning buffer (FFTW's rule for reusing a plan), copy only otherwise | copy in + copy out of every transform (3.3% of depth 2) and a 1.4-1.5 MB buffer per plan per thread (5.2 MB) | no copies, no buffers on the corpus |
| `sync8` workers free their per-thread FFT buffers on exit | **leak**: 150 KB per decode (valgrind "definitely lost"); the API server grew ~11 MB per 54 requests without bound | 0 bytes lost |
| `ft8_downsample`: band written straight to its rotated slot | zero-fill + copy + rotate through a temp with two `%` per element (1.6%) | one pass |
| `gen_ft8wave`: first touch of each phase sample stores `0.0f + term` | 600 KB zero-fill per subtraction | none |
| OSD box/fetch tables: keep `fp` at -1 between calls, restore only the heads a call set; `np` set on insert; `indexes` not reset | 31,000 stores per OSD call (~1%) | one `np` store per inserted pair (4,095 at k=91) + 2 per head used |
| OSD `fp` table sized for the largest ntau the code uses (17) | 2.1 MB (525,001 entries) | 0.5 MB, filled as needed |
| Decode context: dead OSD tables removed (moved per thread long ago) | 2.2 MB allocated per context (per API request), never touched | gone |
| `ds_cx` sized for an in-place r2c of 192000 reals; not zero-filled (filled every pass before any read) | 1.5 MB + zero-fill per context | 0.77 MB |
| Subtraction window spectrum: no zero-fill (cshift writes it all); FFT via `four2a`'s plan cache | zero-fill + a fresh FFTW plan per context | cached plan |
| `subtractft8`: refine trials read `dd0` and write the residual to `xbuf`; the final refined subtraction runs in place; `xbuf` only when refining; the unused `camp` buffer removed | 720 KB copy per trial + 2 full copies per refined signal; 5.5 MB requested per call (4.1 MB once gcc drops the unused `camp`) | 2.6 MB per call (+0.7 MB when refining) |
| `sync8` spectrum and sync surface sized to the searched band (`get_spectrum_baseline_`, which clamps the band, now runs first) | 1920 bins stored, ~1290 read | only what is read |

### Measured result

- Peak heap of one decode (DHAT, busiest file): 21.8 MB → 11.5 MB.
- API server (`FT8_THREADS=4`) resident memory under repeated requests: old
  build 80 → 92 → 103 → 114 MB, still growing (the leak); new build 19.1 MB,
  flat.
- Instructions (busiest file, `-O2`): depth 2 5.27 B → 4.92 B, depth 3
  10.49 B → 9.76 B. All 54 files, 1 thread: depth 2 19.5 → 17.8 s,
  depth 3 37.0 → 34.8 s. API average per request: depth 2 0.252 → 0.231 s,
  depth 3 0.444 → 0.413 s.

### Proof of exactness

Another test program (no longer in this branch) was linked into the old and the
new version. It hashed the decoder's inner values -- the residual audio at every
sync8 call and after every subtraction, every candidate, the downsampled signal,
symbol spectra, soft bits, every decode result -- for each corpus file at depth
2 and 3, with 1 thread (all hooks) and 4 threads (the hooks whose order is
fixed). Checked against itself (identical) and against a one-ulp change to a
single scale factor in sync8 (caught at both depths) before use.

- pipeline fingerprint vs the previous commit: 216 decodes bit-identical
- old against new OSD and sync8, call by call, including a new fuzz mode
  mixing ndeep 3..5 in one thread for the persistent `fp` table: 0 mismatches
- `regress.sh` / `regress3.sh` 54/54; valgrind memcheck on the 4-thread build:
  0 errors, 0 bytes lost

### Found, not changed: refine-dt power measured over the wrong span

In the refine-dt trials, upstream WSJT-X measures the residual power with
`four2a(cx,NFFT,1,-1,0)` -- a real FFT of all 180,000 samples. The
original express8 changed it to `NFFT/2` while keeping `df=12000.0/NFFT`, and this
decoder carries that.
The FFT then covers only the first 90,000 samples (7.5 s of the 12.6 s signal)
and the summed bins sit at twice the intended frequency; for f0 above about
2.9 kHz the sum runs past the FFT output into raw time samples. The goldens
include this behaviour, so correcting it changes decodes (depth 3, and the
stage-50 subtraction of early decodes at depth 2) and must be judged on yield.
