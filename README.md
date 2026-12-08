# opnmml - open-source player for the `.mus` MML music format

A from-scratch C++ port of a game music plugin (an "OPN MML decoder"): it reads `.mus` MML text files
and renders them to audio, emulating the sound hardware of the PC-88 (YM2203 FM + PSG), Sharp X1 (YM2151 FM + PSG)
and MZ-2000 (PWM). It is written from a decompile of the original plugin, with its read-only data tables, and checked
against recordings of the original plugin. No code of the original host application and no Windows API is needed.

## Build and use

    make                      # in an MSYS2 MinGW64 shell; produces mmlplay, mmltrace, mmldump and mmlplayer
    mmlplay --help            # the everyday options;   mmlplay -d --help   also lists the debug-mode options

    mmlplay song.mus song.wav                         # exactly one pass of the song (no looping, no fade-out), machine taken from the file
    mmlplay song.mus song.wav -t 120 -v 24            # 120 s (the song keeps looping), quieter
    mmlplay song.mus psg.wav -t 30 -d -m 0x7          # debug mode: mute channels A,B,C (FM on PC-88): hear only the PSG
    mmlplay song.mus loud.wav -v -20                  # 12 dB louder (a negative volume amplifies; loud parts may clip, a warning says so)
    mmlplay song.mus rel.wav -d -c -e release -G 11.7  # debug mode: DC filter, the equaliser of the public release, +11.7 dB
    mmlplay song.mus rel.wav -d -R                    # debug mode, all of that at once plus the release's 0.45 s of silence and 8 s fade-out
    mmldump song.mus -l                               # what the compiler made of the file, and how long the song is
    mmldump song.mus                                  # (also says, on stderr, what the compiler silently ignores in the file: see below)
    mmltrace song.mus -t 3000                         # chip register writes of the first 3 seconds
    mmlplayer bgm                                     # the interactive player: every .mus file of the folder bgm, controlled from the keyboard

Options are `-x value` (letter, space, value only: `-v 40`, not `-v volume=40`); long forms `--volume 40` and
`--volume=40` work too. Wrong or out-of-range values stop with an explanation and a non-zero exit status.

## The interactive player (`mmlplayer`)

    mmlplayer PATH [PATH ...]       PATH = a .mus file, or a folder: every .mus file in it and in all the folders below it
    mmlplayer --once PATH ...       start in "once" mode: every song plays once and the next file follows (default: "loop")

| Key | Action |
|---|---|
| space | pause / continue (after a stop: play again) |
| `s` | stop with the game's quick fade (about 0.26 s) |
| Left / Right arrow | previous / next file (fade, then switch; after the last file comes the first, and the other way round) |
| Up / Down arrow | louder / quieter (4 volume steps = about 0.9 dB per press) |
| `l` | switch between **loop** (songs repeat for ever, like the game) and **once** (every song plays once), also while playing |
| `[` / `]` | slower / faster by 5 beats per minute (the song's own `t` commands change the tempo again) |
| `1` ... `9`, `0`, `K` | switch channel A ... I, J, K off / on (1 = A, 2 = B ... 9 = I, 0 = J); all channels are on again with the next file |
| `h` | show / hide the list of the keys |
| `q` or Esc | quit |

What the screen shows: three lines that are rewritten in place (nothing is added to the screen when the file changes or when something is pressed):

    Gate of steiner OPM+PSG -from Steins;Gate-
    bgm01_opm.mus   X1   track 1 of 110
    playing  0:08 / 1:17  loop  vol 32  tempo 76  ---DEF  h = controls

The title (an empty line if the file has none), the file name with the machine and the place in the list, and the status line: the state (playing /
paused / stopped), the position in the song and the length of one pass, loop or once, the volume, the tempo and the channels, written with the letters A ... K of the
music text: the letter of a channel that plays, `-` for a channel without music (or one that has finished), `.` for one that you switched off.  The clock is the position in the song at the song's own tempo, not the time that has passed: it stands still while paused, runs slower when you
slow the tempo down, and in a looping song it goes back into the loop when the pass is over, so it never goes beyond the length.  `h` adds
the list of the keys below these lines, and `h` again takes it away.  Only a real message (a file with an error, a warning)
is printed as an ordinary line, above the three lines.

The machine (PC-88, X1, MZ) comes from the file's `#machine` line, and each file is played from a fresh engine.  In a folder the files come first (by
name), then the sub-folders (by name), each in the same way; links to folders are not followed and folders more than 12 levels down are not searched.
A song that has no loop point (or ends with a fade-out) ends by itself in either mode, and the player goes on to the next file.  The list goes round:
after the last file comes the first one (also when the last one ends by itself), and Left on the first file goes to the last.  The player only ends
when you press `q`.  Switching to **once** while a song plays lets it finish the pass that is running and then end; switching back to **loop** before
that keeps it going.

The sound goes to the sound card through the Windows multimedia API (`audio_winmm.hpp`, waveOut, no extra libraries; the Makefile adds `-lwinmm`).
The three lines are redrawn with plain Win32 console calls (`terminal_win.hpp`: it reads where the cursor is and moves it back up, so it keeps
working when the window scrolls); the drawing logic itself is in `screen.hpp`.  Everything else is in `player.cpp`.  Only `audio_winmm.hpp` and
`terminal_win.hpp` contain Windows code; the rest, with all the logic, is tested without a sound card or a real console (`verify/player_test.sh`).

## How it works

    song.mus --compile()--> Song --Mixer::play()--> Sequencer --register writes--> Opx4 chip --> samples --> WAV
    (mmlcomp.cpp)                   (mixer.cpp)      (seq.cpp)                      (opx4.cpp)

| File | Role |
|---|---|
| `mmlcomp.cpp/.hpp` | MML compiler: text to FM tone records, volume envelopes and per-channel bytecode. **The header has the MML syntax reference.** |
| `seq.cpp/.hpp` | Sequencer: plays the bytecode (tempo, loops, LFOs, envelopes, bend...) and turns notes into chip register writes. Steps once per millisecond. |
| `opx4.cpp/.hpp` | The chip: 4-operator FM (OPN 3 ch or OPM 8 ch) plus a 3-voice PSG. State layout and every register are documented in the header. |
| `mixer.cpp/.hpp` | Top level: chip + 4 sequencer slots, 1 ms chunking, master volume, 16-bit clipping. |
| `chiptables.inc`, `tables.inc` | Lookup tables extracted from the original, each documented with its original address. |
| `songlen.cpp` | Song length: a silent dry run of the sequencer that finds the end of the first pass, the loop start and the loop length. |
| `mmlplay.cpp`, `mmltrace.cpp`, `mmldump.cpp`, `cli.hpp` | The command-line tools and their shared argument parser. |
| `player.cpp/.hpp`, `screen.hpp`, `audio_winmm.hpp`, `terminal_win.hpp`, `mmlplayer.cpp` | The interactive player: playlist, keys, screen lines and the sound hand-out (`player`); the block of lines that is redrawn in place (`screen.hpp`); the Windows sound output (`audio_winmm.hpp`) and console (`terminal_win.hpp`); the command line and keyboard (`mmlplayer.cpp`). |

Function names in comments such as `[sub_1001A6E0]` are the names of the original functions (the number is their address
in the original), so any function can be compared against the original code. The chip keeps the original's flat state layout (same dword numbers) on purpose; the names
(`OP_PHASE`, `CH_FREQUENCY`...) are listed in `opx4.hpp`.

## What has been verified

Everything below was compared with the ORIGINAL plugin DLL by running its own code in a CPU emulator (see
`verify/README.txt`), not only against recordings:

* **Chip**: identical samples to the DLL's chip in all six chip modes (random register writes), and the whole internal
  state identical after every command; both example songs identical for 6 s.
* **Whole engine** (compiler + sequencer + chip + mixer): both example songs identical for 15 s on their own machine.
* **Compiler**: 4,515 boundary-value programs and about 7,000 random programs give the same accept/reject verdict, error
  line and compiled output (bytecode, tone and envelope tables) as the DLL's compiler.
* **Random songs**: about 100 random songs using every bytecode command, on random devices (also combinations the game never
  uses), give identical audio.
* **Recordings of the game itself** (Windows sound enhancements switched off, see `calib/`): a test song of 64 FM and PSG tones has the same
  level to three decimals (DS mode on and off) and the same tuning (0.0 ppm); the PSG square waves are sample-for-sample identical in 9 or
  10 of 13 tones.  A whole song (`bgm05_fm3`, 98 s) runs at the same speed to 0.03 ppm, every frequency band has the ratio 1.000 and the waveforms
  correlate at 0.994 in 100 ms windows.  (The speed match also shows that the game really has the tempo rounding described below.)
* **The public release of a song** (`bgm01_x1`): same notes, timing and tuning; it differs only by post-production (louder, a gentle equaliser,
  no DC offset, a fade-out).  With a gain, an equaliser and a DC filter applied to our render the level and tone agree within 0.2 dB.
* Sanitizer runs (AddressSanitizer/UBSan) and corrupted-input tests: no crashes.
* **Warnings of the compiler** (`verify/warn_test.sh`, no DLL needed): every kind of warning with its line and column, clean text, the shipped files (108 of the 110 are
  clean; the other two have a comment that was typed with one slash), and a soundness test: lines of the kinds that are warned about are inserted into valid files at many
  places and the compiled result (code, tones, envelopes, title) never changes, while each inserted line gets exactly one warning; the title warnings are checked against
  what the compiler really makes of such a title.  75 checks, clean under AddressSanitizer/UBSan, 28 deliberate breakages of the warning code all caught, and how the four programs
  show the warnings is tested.  That adding the warnings changed nothing in the compiler is shown by the differential tests against the original DLL (compile_boundary,
  compile_fuzz, song_fuzz: 0 mismatches) and by comparing the tools from before the warnings with the new ones on 3000 randomly damaged copies of the shipped files (identical).
* **Interactive player** (`player.cpp`, `screen.hpp`, `verify/player_test.sh`, no sound card or console needed): the sound it hands out is
  sample-identical to the engine driven directly and to `mmlplay -t`, whatever chunk size it is pulled in and through a fake sound device; every key
  (pause, volume, tempo, channels, stop fade, next / previous, once / loop switch, help) is checked against the engine given the same operation at the
  same frame; bad files, folders and sub-folders, the clock (it follows the music at the song's own tempo, also past 48 seconds) and the three-line screen are tested, the screen against a
  simulated console that scrolls like a real one.  204 checks, clean under AddressSanitizer/UBSan, also run as a 32-bit program (where `long` has 32
  bits like on Windows), and 43 deliberate breakages of the player and of the screen code are all caught.  The Windows sound output and the Windows
  console code (about 100 lines in all) were compiled for Windows but not run in the test environment.

## Differences from the original

Things this port does differently ON PURPOSE:

1. **Bugs of the original that are not copied.**  A pitch bend on a note of length 0, a stray `]` and a bend with no target note make the original
   crash or read past the line; this port rejects such files with an error.  A tempo of 0 or below is ignored (the original divides by zero).  The
   original clears the wrong title when a song is loaded (the title of song 11 x N instead of N, which corrupts memory for N >= 6); the port clears
   the right one.  A song that fails to compile leaves the slot as it was (the original keeps half-compiled data).  An out-of-range slot is an error.
2. **Additions that the original does not have:** play a song once instead of looping it (`Sequencer::setLooping`), the measurement of a song's length
   (`songlen.cpp`), the one-pass output of `mmlplay` with a natural release tail, the interactive player `mmlplayer`, the debug mode with its options, and warnings when the device and the
   file do not fit (a PC-88 file on the X1 chip, music on channels that are silent on the MZ chip), and **warnings**: every program that compiles a file says, on stderr, what the compiler silently ignores in it (prose, an indented or lowercase channel line, an unknown
   #directive, a title without quotes, a last line without a newline, ...; see MML_REFERENCE.md, section 1).  They are always on and there is no switch (redirect stderr to hide them).  The master volume accepts -200 to 512 (the original takes any number; -200 is already
   45 dB of clipping).  Optional processing after the engine, off by default (debug mode: `-G` gain or normalise, `-c` DC filter, `-e release`
   equaliser, and `-R` for all of it at once together with the silence at the start and the fade-out of the public release; `-v` with a
   negative value is not a debug option).
3. **Not ported:** everything that only talks to the host program (the script class, the sound decoder interface, DirectSound).
4. Output is sample-exact only for a given render block size (`-b`, default 128, which is what the DLL's DirectSound path uses): the 1 ms sequencer
   stepping inside a block shifts note onsets by a few samples when the block size changes.  It sounds the same.

## Kept on purpose (the same as the original, even where it looks odd)

Real `.mus` files were written against these behaviours, so they are copied exactly:

* **The tempo is rounded down:** songs run 0.3 to 2 % slower than the nominal tempo (9 % at `t8`; `t1` never advances), and every song starts after
  about 11 ms of silence.  (`MML_REFERENCE.md`, section 7.)
* **Language oddities:** a trailing `//` comment on a channel line joins it to the next line; the octave range is checked after every command; the delay
  of an amplitude LFO is used up by the first note; lowercase or indented channel lines and a last line without a newline are ignored silently; an
  unused song number plays the first song of the slot; in the X1 dialect a tone's DT2 value lands in the AMS byte (section 12 of the reference).
* **Chip oddities:** OPN register 0x27 (channel-3 mode) never takes effect; FM channels D-H of the X1 chip are cut at key-off like PSG voices; on the
  MZ chip all FM channels are silent.
* **Chip features that are not there:** the second register port of the OPNA (YM2608: FM channels 4-6, ADPCM, rhythm sounds) and SSG-EG, an FM envelope
  mode of the OPN family (registers 0x90-0x9F; writes are remembered and ignored).  The PC-88 dialect has 3 FM + 3 PSG channels, the X1 dialect 8 FM + 3 PSG.
* **Noise:** the PSG noise is a fixed-seed shift register that keeps stepping while the chip runs, and the table behind the X1 chip's noise and the
  random LFO is built with the Visual C++ `rand()` formula, identical to the original's table.  Where in the noise sequence a note starts depends on
  tiny timing differences, so noise is never sample-exact against a recording.

## Known limits of the comparison with recordings

A recording made with Windows sound enhancements ON (here: SoundAlive) shows a smooth tilt, about 0.92x below 300 Hz and 1.23x above 4 kHz; the same
tilt appears on a plain WAV file played without the game, so it is the sound-card setting and not the game or the engine.  Record with the
enhancements off (see `calib/README_CALIB.txt`).
