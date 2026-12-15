# PicoMarket

A real-time stock and crypto market simulator for the
[ClockworkPi PicoCalc](https://www.clockworkpi.com/picocalc), written in C
for the Raspberry Pi **Pico 2 / Pico 2 W** (RP2350).

You trade alongside up to 32 AI funds, a crowd of retail traders and a
market maker, all using one shared order book. Prices move with order flow,
company news, quarterly earnings, dividends, the economic cycle (GDP,
inflation, central-bank rates) and a separate crypto boom/bust cycle.

| | | |
|---|---|---|
| ![menu](docs/screens/00_menu.png) | ![market](docs/screens/02_market.png) | ![asset](docs/screens/03_asset.png) |
| ![ticket](docs/screens/04_ticket.png) | ![portfolio](docs/screens/06_portfolio.png) | ![brokers](docs/screens/11_brokers.png) |

## Features

- **Worlds generated from a seed.** You choose 6–34 companies across 10
  sectors, 0–10 coins (including a $1 stablecoin) and 0–32 AI brokers. The
  same seed and settings always produce the same world.
- **Order book.** Big orders walk the book and suffer slippage. Resting limit
  orders from you and the AI funds trade against each other.
- **Order types.** Market, limit (Day/GTC), stop, trailing stop, TWAP
  (split across hourly slices) and bracket orders. In a bracket, the
  stop-loss and take-profit cancel each other when one fills. You can amend
  or cancel any working order, and set price alerts.
- **Shorting and margin.** A short locks 150% of its value in cash. Borrow
  fees rise as short interest grows, and shorts pay out dividends. If your
  equity drops below 30% of your short exposure, a margin call forces a
  buy-in.
- **AI brokers.** Each one runs a strategy: value, momentum, mean
  reversion, news, income, macro rotation, crypto hype, whale or index.
  A league table ranks them against you. Funds that blow up are replaced.
- **10 screens.** Market, Asset (candles or line chart, fundamentals, live
  book), Portfolio, News, Log/tape, Orders, Brokers, Economy, Saves, Help.
- **Command line.** Press `:`, then type something like
  `buy NOVA 100 @ 41.5 gtc sl 38 tp 50` or `sell NOVA all trail 8`.
- **Real time with pause.** Choose from six speeds. The game pauses itself
  when a stop fires, an alert triggers or you get a margin call.
- **Saves.** There are three save slots plus an autosave every 20 trading
  days. They are stored in the Pico's flash.
- **Admin sandbox.** Commands for cash, repricing, news shocks, pumps,
  forced earnings, no-margin mode, free trades and revealing fair values.
  Games where these were used are flagged.

## Controls

| Key | Action |
|---|---|
| `Space` | Pause or resume the clock |
| `+` / `-` | Speed up or slow down. `.` steps one hour while paused |
| `1`…`9`, `0` | Switch screens. `Esc` returns to Market |
| `↑` `↓` `Enter` | Move through lists and open items |
| `B` `S` `H` `C` | Buy, sell, short or cover the selected asset |
| `:` or `/` or `Tab` | Open the command line (`help` lists commands) |
| `F5` | Quick-save to slot 1 |
| `M` | Main menu |

The in-game Help screen (`0`) explains orders, margin and every command.

## Building for the PicoCalc

Requirements:

- the [Pico SDK](https://github.com/raspberrypi/pico-sdk) (2.x)
- `arm-none-eabi-gcc`
- CMake

```bash
mkdir build && cd build
cmake .. -DPICO_SDK_PATH=/path/to/pico-sdk      # PICO_BOARD defaults to pico2
make -j
```

To flash it:

1. Hold **BOOTSEL** on the Pico 2 while you plug it into USB.
2. Copy `build/picomarket.uf2` onto the drive that appears. A prebuilt copy
   is in `dist/picomarket.uf2`.

If the screen stays black, flash `dist/picomarket_diag.uf2` first. This
hardware check:

1. Blinks the Pico's LED.
2. Fills the screen red, green, blue and then white.
3. Shows the code of each key you press.

The display (SPI1, GP10–15), keyboard (I2C1 at 0x1F, GP6/7) and pinout
follow ClockworkPi's published PicoCalc examples. If your panel shows
glitches, rebuild with a lower SPI clock, for example
`-DLCD_SPI_HZ=20000000` added to the compile definitions.

Memory use: about 113 KB of code and 247 KB of RAM. The game state is
184 KB, and a 4-bit framebuffer takes 51 KB. Saves use the top ~740 KB of
the 4 MB flash.

## Desktop harness (tests and screenshots)

The same game code builds on Linux and macOS without any graphics library:

```bash
cd platform/desktop && make
./picomarket_host --selftest                 # engine tests + 500-day soak
./picomarket_host --script ../../tools/shots.txt   # scripted tour, writes PPM screenshots
```

The self-test checks:

- fills and rejects
- walking the book
- limit, stop, trailing, bracket and TWAP orders
- margin calls
- that units are conserved across every account
- realised volatility against each asset's target
- the save/load round trip
- determinism (same seed, same world)

## Layout

```
src/                 game: model, simulation, AI brokers, UI (portable C11)
platform/picocalc/   LCD, keyboard, flash saves for the PicoCalc
platform/desktop/    headless harness for tests and screenshots
tools/               font converter, screenshot script
```

## Credits

The font is [Spleen](https://github.com/fcambus/spleen) 6x12 by Frederic
Cambus, BSD-2-Clause (see `FONT_LICENSE`). PicoMarket is an original game.
