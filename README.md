# Open It UP: The PREX 3 Reimplementation

An open-source reimplementation of the **Pump It Up: The PREX 3** (2003) engine, made to play the game on modern platforms without the original arcade hardware. It follows Open It UP: 1st, 2nd, 3rd, 3rd SE, The Collection, Perfect Collection, EXTRA, The Premiere, The PREX, The Premiere 2 and The PREX 2 Reimplementation. The PREX 3 is the last game of the MK3 era and builds on The PREX 2's engine (the one later called **Rebirth**), with a new mode, a new song selection, new results and new screens, so everything was read again from its own binary (`X3.1.MK3`).

> **New, in testing.** The whole machine runs: the warning, attract loop and demo, logo, title, how-to-play screen, the song selection, the game in every mode the selection offers (Normal, Hard, Crazy, Half-Double, Double, Nightmare and Battle) with the held notes and the 3D backgrounds, results, the stage pictures, the extra stage, the game over and the service menu, all checked frame by frame against the game's own program run in an emulator. There is little footage of the original to compare with, so expect small differences.

> This repository contains no game files. You need your own copy to play.

> **Web version:** it only works from a web server. Double-clicking `piu.html` will not load the game. See [Web version](#web-version).

## About

Open It UP replicates the behavior of the original binary: game rules, timing, scoring, the life bar, screens, the service menu and game modes. The goal is to behave like the machine, not to reinterpret it. That is why the game runs at a fixed 60 frames per second, at any resolution you want, and why **the original's bugs are kept on purpose** (see [Original bugs kept on purpose](#original-bugs-kept-on-purpose)): they are part of how the machine played.

- **Open source.** All the code in this repository is under the [MIT](LICENSE) license. Anyone can study it, fix it or port it.
- **BYOG: bring your own game.** The engine includes no images, music, charts or code from the original game. The launcher reads a backup of your own copy and extracts the files once, on your own computer. Nothing is uploaded anywhere.
- **100% AI-assisted.** This project was made entirely with the help of artificial intelligence. We aim to make the game available and preserve it, not to produce handcrafted work. Fixes are welcome.
- **Preservation.** We support the preservation and rescue of abandonware. Arcade games depend on hardware that ages and disappears, and this is an attempt to keep this one playable.

### What The PREX 3 brings

- **Nightmare,** a new mode for one player on both pads, after Double in the selection, with its own charts and difficulty marks.
- **A new song selection:** the songs as a wheel of cards, two songs to a card, the upper corners changing the mode and the lower ones the song, with a 60-second clock.
- **New results:** each count spins into place digit by digit, then the grade and CLEAR or FAILED.
- **Half-Double's own screen** (life bar and frames), a glow on held notes, and two new codes: hidden fixed arrows and a speed that keeps changing.
- **The song ends with its music.** The PREX 3 also ends a song when its music stops, not only at the end of its chart.
- **A warning screen** at power on, and a new game over.
- **Its own lock.** The disc's files are encrypted and the machine needs its security chip (a Namco CAT702, with a key of its own) to read them. The extractor answers the chip's questions with a model of it, recovered from the 100 questions and answers stored in `PIU.EXE` itself, so no dump of a board is needed.

## Download and play

Download your version from the **Releases** section of this repository. None of them include game files.

| Version | File | Status |
|---|---|---|
| Windows | `.exe` | New, in testing |
| macOS (Apple Silicon) | `.zip` with the `.app` | New, in testing |
| Web | `.zip` (needs a web server, see [below](#web-version)) | New, in testing |

You will need these files from your own copy:

| File | Purpose | Required? |
|---|---|---|
| The PREX 3's CHD (any file name) | BGAs, steps, sprites, song cards, title pictures and the music | Yes |
| `piu10.u9` | Extra sound effects (grades, coins, menus and more), the same file the O.B.G. uses | No, but those effects will be missing |

The PREX 3's disc is a CD-Extra: two audio tracks, then the data in a second session. The CHD must keep all three tracks. To make it from a BIN/CUE backup, use `chdman` (part of MAME's tools, for example from `brew install rom-tools`):

```
chdman createcd -i game.cue -o game.chd
```

The launcher checks the disc's contents, not the file's name. It needs The PREX 3's disc (with a `PIU.EXE` that calls itself `PUMP IT UP (PREX 3 / %d)`).

**Windows.** Put the `.exe` in its own folder and open it. The program is not signed, so Windows may block it: choose **More info > Run anyway**.

**macOS.** Unzip the file, put the `.app` in its own folder and open it. It is not signed by Apple, so macOS will block it the first time: allow it in **System Settings > Privacy & Security > Open Anyway**.

To modify the game or compile it yourself, see [BUILDING.md](BUILDING.md).

### Web version

The web version **needs a web server**. If you double-click `piu.html`, the browser opens it as a local file and blocks the storage the game needs, so it will not load.

1. Unzip `OpenItUPPREX3-Web.zip` into its own folder.
2. Open a terminal in that folder and start a local server ([Python](https://www.python.org/downloads/) required; on Windows, use `py` if `python3` is not found):

   ```sh
   python3 -m http.server 8000 --bind 127.0.0.1
   ```

3. Open <http://localhost:8000/piu.html> in a recent browser with WebGL 2 (Chrome, Edge, Firefox or Safari). Keep the terminal open while you play; `Ctrl+C` stops the server.

Any other web server works too. To put it online, upload the contents of the `.zip` to a static host served over **HTTPS**. Never upload the game files: each visitor picks their own copy, and it is extracted in their browser.

### Updating and saved data

Download the new version and replace the program. On Windows and macOS, keep the `Data` folder next to it so you don't have to extract again. On the web, reload the page with `Cmd+Shift+R` or `Ctrl+Shift+R`.

| Version | Extracted files | Settings, controls and the machine's settings |
|---|---|---|
| Web | That site's browsing data | That site's browsing data |
| macOS and Windows | `Data` folder, next to the game | `Data/settings.json` and `Data/eeprom.bin` |

On the web, clearing the site's data means extracting again. If macOS or Windows cannot write next to the program, they use `~/Library/Application Support/Open It UP PREX 3` or `%LOCALAPPDATA%\Open It UP PREX 3`. Other versions of Open It UP keep their files apart, so they can live side by side.

## How to play

1. In the launcher, choose the game's CHD (any file name) and, if you have it, `piu10.u9`. You only do this once.
2. Adjust the settings, such as the aspect ratio and screen filter (turn on [AUTO PLAY](#auto-play) if you play without a dance pad), then press **Launch game**. Launching is like turning the machine on: it starts with no credits.
3. Insert coins. By default, 5 coins are 1 credit (9 credits at most), and each player pays one credit.
4. Step on the **center** of your pad on the title screen.
5. In the song selection, the **lower corners** move through the songs (hold them to keep moving) and the **upper corners** change the mode: up-right goes Normal, Hard, Crazy, Half-Double, Double, Nightmare and back to Normal, up-left the other way. With two players, the modes for one player on both pads become **Battle**.
6. Step on the **center** to choose the song in the middle (its preview plays) and again to play it. If nobody does, the song in the middle starts when the 60-second clock reaches 0.
7. Step on each arrow as it reaches the fixed arrows at the top. Keep a **held note** pressed until its end.

With SHOW HELP on (and GAME MODE Normal), a how-to-play screen comes before the selection. While nobody plays, the attract loop has three turns: the logo, the title and a demo song.

A second player can join during the selection by stepping on their center panel, if there is a credit. If the first player was in Half-Double, Double or Nightmare, the game becomes Battle.

### Controls

These are the default keys.

| Panel | Player 1 | Player 2 |
|---|---|---|
| Up-left ↖ | `Q` | `U` |
| Up-right ↗ | `E` | `O` |
| Center ● | `S` | `K` |
| Down-left ↙ | `Z` | `M` |
| Down-right ↘ | `C` | `.` |

| Action | Key |
|---|---|
| Insert coin (COIN1) | `5` or `6` |
| Service menu: open and move (TEST) | `F2` |
| Service menu: select (SERVICE) | `F3` |
| CLEAR button | `F4` |
| Back to the launcher (turns the machine off) | `Esc` |
| Close the game | `Cmd+Q` on macOS, `Alt+F4` on Windows |

On some Macs the `F` keys need `Fn`. Game keys do not work in the launcher. Outside the service menu, SERVICE also counts as a coin (counted apart in BOOKKEEPING). The machine has a second coin slot, COIN2; the port has no key for it. CLEAR empties the coins.

To change them, open **Additional settings > Map controls** in the launcher. Click a panel, coin or service button, press the key you want, and press **Save** when you are done. A key cannot be used for two things. **Reset** restores the defaults, and `Esc` cancels. `Esc` cannot be assigned.

### Audio calibration

If the music feels out of step with the arrows, open **Additional settings > Calibrate audio** in the launcher. Listen to the beat, press any key on each one 20 times, and press **Save**. The arrows then wait for what you actually hear. It does not change the game's rules or timing windows. Calibrate again if you change speakers or headphones. **Set to 0** turns it off.

### Adaptive aspect ratio

**Adaptive (fills the screen)** in **Aspect ratio** stretches the game to the whole window, or the whole screen in fullscreen, whatever its shape: 16:10 like many Macs, 21:9, or a window you resized. **Original (4:3)** keeps the shape of the arcade monitor and **Widescreen (16:9)** stretches it to 16:9. Adaptive is not part of the original game.

### CRT Filter

**Screen filter** lets you play as if on an arcade monitor. **CRT Filter** works with every aspect ratio. **CRT Filter (Bezel)** is only offered with **Widescreen (16:9)**: the game keeps its 4:3 shape inside a 16:9 bezel. Both have soft scanlines on the game's 480 lines, the fine grid of a tube and a little glow around bright things. The game is still drawn at your screen's resolution, so nothing gets blurry. They only change how it looks, not the game, and they are not part of the original game.

The bezel is `Data/crt/bezel.png`, next to the game; it is written there the first time you use **CRT Filter (Bezel)**. To use another one, replace that file with a PNG of any size whose middle is see-through: the game puts the picture in the see-through window, and the frame's shadow falls on its edges. If the file cannot be read, the game goes back to the one it carries. The web version uses `bezel.png` next to `piu.html`.

### AUTO PLAY

To follow the songs without a dance pad, turn on **AUTO PLAY (every arrow PERFECT)** in **Additional settings**. The machine steps every arrow and holds every held note at its exact time, and judges them PERFECT; your own steps still light the pads but do not count. It works in every mode, with one or two players.

Songs played with AUTO PLAY count like any other: the score and the grade show them, and they can earn the extra stage. It is saved with the other settings, so remember to turn it off when you want to play for real. It is not part of the original game and does not change the demo.

### Anti screen burn

The PREX 3 draws some things only on some frames, so they flicker 20 or 30 times a second (on a CRT they looked dimmer): the full life bar's flash, the red life bar when the life is low, and the DEMO PLAY sign of the attract loop. Shown for a long time, that flicker can leave marks on some modern screens. Turn on **Anti screen burn (no flicker)** in **Additional settings** and they stay on screen without flickering, at the brightness the flicker gives to the eye. It only changes how they look, not the game, and it is not part of the original game.

## Game rules

### Judging

Each row is judged as a whole: the worst judgment of its arrows counts once. LEVEL in the service menu chooses the windows. The game scales them with each song's tempo, so they always last the same time:

| LEVEL | PERFECT | GREAT | GOOD | BAD |
|---|---|---|---|---|
| 1. Easy | 58 ms early to 100 ms late | 100 to 142 | 142 to 183 | 183 to 225 |
| 2. Normal | 42 ms early to 83 ms late | 83 to 125 | 125 to 167 | 167 to 208 |
| 3. Hard | 25 ms early to 67 ms late | 67 to 108 | 108 to 150 | 150 to 192 |

The times are rounded. A row that goes past the BAD window with an arrow not stepped is a MISS. Each part of a held note (its start, every row of its body and its end) is judged like an arrow: keeping the panel pressed steps it when it reaches the fixed arrows.

### Score and life

| Judgment | Score | Life |
|---|---|---|
| PERFECT | 1,000, and 1,000 more from a combo of 4 on | + gain x 12 / 1000, then gain + 20 |
| GREAT | 500, and 1,000 more from a combo of 4 on | + gain x 10 / 1000, then gain + 16 |
| GOOD | | |
| BAD | breaks the combo | -50, gain - 350 |
| MISS | breaks the combo | loses a quarter of itself and 20 more, gain - 700 |

**GOOD no longer breaks the combo.** The life starts at 500. The gain stays between a minimum and a maximum set by LEVEL (200 to 1,000, 100 to 900 and 0 to 800; it starts at 500, 300 and 100). The ratio that decides the grade is (PERFECT + 0.9 GREAT + 0.6 GOOD - 0.5 BAD - MISS + 0.03 x max combo) / arrows; in Event mode the max combo does not count.

### Stages

A stage is cleared when either player has a ratio of 0.6 or more. With STAGE BREAK on, from the stage it names on (never on the first stage of Normal), a life of 0 ends the game; with two players, both lives must reach 0. **More than 50 MISSes in a row end the game at any time.** After three cleared stages, if a player had a ratio over 0.9 in all three, the game goes on to an **extra stage**. The results show one of six grades; Battle shows a winner and a loser instead. In Event mode the results wait for the players (up to 100 seconds): each player's center moves them on.

## Codes

Step them on the pad during the song selection (UL = up-left, UR = up-right, DL = down-left, DR = down-right, C = center).

| Code | Modifier |
|---|---|
| UL UR UL UR C | Speed: x2, x3, x4, random speed, then back to x1 |
| UL UR UL UR UL UR UL UR C | Random speed: a new speed every 48 rows |
| UL UR DL DR C | Vanish: the arrows fade before the fixed arrows; entered again, the arrows are not seen at all |
| DR DL UR UL DR DL UR UL C | Mirror |
| UL UR UL UR DL DR DL DR C | Random arrows (not in Division) |
| UL DL UR DR DR UL UR DL C | New: the fixed arrows and the modifier icons are hidden during the song |
| DR DL UR UL DR UR DL UL C | New: the speed keeps changing with the song's time (faster songs change between x1 and x2, slower ones between x2 and x3) |
| DL DR DL DR DL DR | Everything off |

## Differences from the original

The game's rules and screens follow the original program. These differences are on purpose:

- **Loading takes no time.** The original read every screen, song and background from the CD while the picture stood still; the port has the files ready. Screens that only showed while something loaded go by at once (see [the attract loop](#secrets-and-curiosities)).
- **The song's title picture.** The original puts the song's title picture on the screen, loads the song and then waits until 4 seconds have gone since the song was chosen, so the port shows the picture for 4 seconds before the music starts. The demo shows none, like the original.
- **The keyboard.** The original's keyboard keys are not ported; the port's keys are the ones in [Controls](#controls).
- **COIN2.** The machine's second coin slot has no key.
- **Options of the port.** AUTO PLAY, the audio calibration, the aspect ratios, the CRT filter and the anti screen burn are not part of the original game; by default they are off, the aspect ratio is the original 4:3 and the calibration is 0.

## Work in progress

The whole game is read from the binary and checked by the tests (every chart of the disc plays to the end with AUTO PLAY and no MISS, held notes included). What the binary can't show is how the machine's screen looked; captures of the real game are welcome to compare.

## Secrets and curiosities

- **X3.1.MK3.** The title screen prints the program's version in its top right corner, with a shadow.
- **Cancelled songs on the disc.** The song cards come two to a card, and three cards keep a half for a song that was cut before release: *Just a Girl* (No Doubt), *Objection* (Shakira) and *It's My Party*. Only those pictures are left: the disc has no music, steps, background or title for them, `STAGE.CFG` and the program do not name them, and the disc's two CD audio tracks are 20 minutes of silence, so they can't be played.
- **Ninety-nine marks.** In Nightmare, three songs (*Empire of the Sun*, *Get the Party Started* and *Come to Me*) have a level of 99 in `STAGE.CFG`, and the selection really draws 99 difficulty marks, a row that runs far off both sides of the screen.
- **LANGUAGE hardly changes anything.** Portuguese and Spanish only change the PLEASE WAIT sign of a player who is not in. The title reads its PRESS START and INSERT COIN signs from a table with a place for each language, but all four places point to the same English frames, and every other screen is the same in every language.
- **Division is still there.** The program keeps the mode, its song list and its charts, but the selection never offers it.
- **Screens that are never shown.** A Battle screen with rounds and a winner (`085.DAT`), a 42-second BanYa theme tagged `NAMEINPUT` (`085.AUD`, apparently for entering a name), `084.DAT`, the second stage's picture (`LT02.DAT`), The PREX 2's selection (`SELECT.DAT`) and other versions of the logo, the title and the how-to-play screen (`X81`, `82K`, `03K`) are on the disc, but the program never loads them.
- **Random arrows move the held notes whole.** RANDOM shuffles the columns of rows without held notes five times; a row that starts a lone held note moves it, with every row after it, to a random column.
- **Debug options.** The program's `run` command still takes `/play` (a song without results) and `/testmode2` (a test that goes through the songs), and its keyboard handler ends a song at once with fixed results; none of it can be reached from the pads, and the port has none of it.
- **With credits, the attract loop rushes to the title.** The logo and the demo end as soon as there is a credit, and in FREE PLAY or EVENT the game always counts 99. On the arcade each screen first loaded its file from the CD, with the screen black meanwhile; on a modern computer the files load at once, so they only flash by. The port keeps the original sequence and does not add the loading pauses.
- **60 Hz.** The program opens its Voodoo screen at 60 Hz, so its frame-counted animations run at the same speed in the port.
- **The chip answers itself.** `PIU.EXE` keeps 100 questions for the CAT702 with the answers it expects; they were enough to rebuild the chip's key.

### Original bugs kept on purpose

- **The second stage shows the first stage's picture.** The program names `LT01.DAT` for both, so `LT02.DAT` is never seen.
- **The extra stage needs a hair more than 0.9.** The three stages' ratios are compared with 0.9 as a double, and a ratio of exactly 0.9 (stored as a float, a hair under) does not count.
- **The Hard demo plays Normal songs.** The demo counts in the Hard list's size but takes songs from the first entries of the whole table.
- **Held notes are harder in the modes on both pads.** In single, a held panel steps any part of a held note that has reached the fixed arrows; in Half-Double, Double and Nightmare the part must still be inside the PERFECT window.
- **The life bar jumps on the first frame of a beat.** Its wave reads a value outside its table, so on that frame the bar is drawn from far off the left edge of the screen (the port cuts it at the edge).

## Service menu

Press `F2` at any time to open it: SETUP MENU with I/O TEST, EEPROM TEST, SCREEN TEST, GAME OPTION, COIN OPTION, SOUND TEST and BOOKEEPING (sic).

| Option | Values | Default |
|---|---|---|
| GAME MODE | Normal, Event (one song per credit) | Normal |
| LEVEL | 1. Easy, 2. Normal, 3. Hard (judging windows and life) | 2. Normal |
| STAGE BREAK | Off, 1 to 4 Stage | 2 Stage |
| LANGUAGE | English, Portuguese, Spanish (Korean is turned into English whenever GAME OPTION is drawn) | English |
| DEMO SOUND | Off, On | Off |
| SHOW HELP | Off, On | Off |
| COIN1 SETTING | Free play, or 1 to 10 coins per credit | 5 |
| COIN2 SETTING | 1 to 9 credits per coin | 1 |

SOUND TEST plays the songs of `STAGE.CFG` one after another (AUDIO) and the effects 0 to 34 (EFFECT SOUND).

## Disclaimer

This is a fan project with no affiliation with Andamiro or the Pump It Up rights holders. Trademarks and game content belong to their respective owners. Only use files obtained from a legal backup of your own copy.

## Thanks

The setup screens use the [Inter](https://github.com/rsms/inter) typeface, under the [SIL Open Font License](assets/fonts/OFL-Inter.txt).

To the whole Pump It Up community: to everyone who has kept the machines alive, documented the game and kept dancing for more than 25 years. This is for you. We hope you enjoy it.
