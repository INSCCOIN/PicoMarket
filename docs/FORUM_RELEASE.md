# [Release] PicoMarket: a real-time stock & crypto market simulator for the PicoCalc

Hi all! I'd like to share **PicoMarket**, a trading game written in C for the PicoCalc with a **Pico 2 / Pico 2 W** (RP2350).

You trade against up to **64 AI funds**, a crowd of retail traders and a market maker. Everyone uses the same order book. Prices move with order flow, company news, earnings, dividends, the economic cycle (GDP, inflation, central-bank rates) and a separate crypto boom/bust cycle. Nothing is scripted: every world is generated from a seed.

![Market](https://raw.githubusercontent.com/insccoin/picomarket/main/docs/screens/02_market.png) ![Asset](https://raw.githubusercontent.com/insccoin/picomarket/main/docs/screens/03_asset.png) ![Chart](https://raw.githubusercontent.com/insccoin/picomarket/main/docs/screens/24_chart.png)

![Portfolio](https://raw.githubusercontent.com/insccoin/picomarket/main/docs/screens/06_portfolio.png) ![Options](https://raw.githubusercontent.com/insccoin/picomarket/main/docs/screens/26_options.png) ![Economy](https://raw.githubusercontent.com/insccoin/picomarket/main/docs/screens/43_economy.png)

## Download

**GitHub:** https://github.com/insccoin/picomarket

- `dist/picomarket.uf2`: the game
- `dist/picomarket_diag.uf2`: a hardware check (screen, SD card, sound, key codes), in case something doesn't work

**To install:** hold **BOOTSEL** on the Pico 2 while you plug in USB, then copy `picomarket.uf2` onto the drive that appears. Saves and settings go into a `PicoMarket/` folder on the SD card (FAT32 or exFAT). The game also runs without a card, but you can't save.

> **Needs a Pico 2 / Pico 2 W (RP2350).** It won't run on the original Pico (RP2040): the game state alone is about 390 KB of RAM.

## What's in it

**Markets**
- 0–128 stocks across 10 sectors, 0–96 coins (including a $1 stablecoin that can lose its peg), and 0–64 AI brokers, all set when you start a world
- **Bonds and the yield curve:** T-bills, 2/10/30-year government bonds, high-yield, inflation-linked and municipal bond funds. The curve can invert, and a recession often follows.
- **Index funds:** a whole-market fund plus one ETF for each sector
- **Futures and currencies:** PX index, crude oil, gold, EUR/USD, GBP/USD, USD/JPY and AUD/USD, with contango/backwardation, carry, daily settlement and rolling
- **Options:** calls and puts priced with Black-Scholes, at 7 strikes and 3 expiries
- Companies get into debt crises, go bankrupt, get bought out and IPO. Stocks split, and coins halve, burn, unlock supply and redenominate.

**Trading**
- Market, limit (Day/GTC), stop, trailing stop, TWAP and bracket orders. Big orders walk the book and suffer slippage.
- Shorting with borrow fees and margin calls
- Fractional shares, price alerts, dividend reinvestment
- A command line for fast traders: `buy NOVA 100 @ 41.5 gtc sl 38 tp 50`, `sell NOVA all trail 8`
- Rumours and insider tips. Profit on a tip and the regulators may come after you.
- Optional profit tax with short- and long-term rates

**Screens**
- Market list with 4 views, a sector heatmap, full-screen candle charts with moving averages, a live order book
- Portfolio analytics (beta, drawdown, Sharpe ratio, rate and crash stress tests) and a trade review (win rate, profit factor, best and worst trades)
- An Economy screen with a yield chart and a 63-day calendar of rate decisions, earnings, dividends and expiries
- An AI broker league table to rank yourself against value, momentum, macro, crypto-hype and whale funds
- News that explains why the market moved

**On the PicoCalc**
- Real time from x0.25 to x100, or pause and step by the hour, day or week
- 12 colour themes, 4 fonts (Spleen, Tamzen, Gohu, Crisp), colour-blind chart modes, and a configurable header bar
- Trade sounds through the speakers
- 8 save slots plus autosave, as readable text files on the SD card. There is also an optional CSV trade journal to open in a spreadsheet.
- Optional CPU speed setting up to 300 MHz, with a dynamic boost mode that only overclocks while the game is busy
- An admin sandbox (`admin crash 20`, `admin ipo`, `admin rate 8`…) for anyone who wants to break the economy

## Controls (quick version)

| Key | Action |
|---|---|
| `Space` | Pause / resume |
| `+` / `-` | Speed |
| `1`–`9`, `0` | Switch screens (`0` = Help) |
| `B` `S` `H` `C` | Buy, sell, short, cover |
| `:` or `Tab` | Command line (`help` lists commands) |
| `G` / `O` | Full-screen chart / option chain |
| `F5` | Quick-save |

The in-game Help screen covers everything else.

## Building from source

You need the Pico SDK 2.x, `arm-none-eabi-gcc` and CMake:

```
mkdir build && cd build
cmake .. -DPICO_SDK_PATH=/path/to/pico-sdk
make -j
```

The same code also builds as a headless desktop harness on Linux and macOS, with a self-test suite and scripted screenshots. Details are in the README.

## Credits

The LCD and SD drivers come from **CalcIDE**, and the pinout follows ClockworkPi's PicoCalc examples. The SD card uses FatFs by ChaN. The fonts are Spleen (Frederic Cambus), Tamzen, Gohu and Terminus; their licences are in `FONT_LICENSE`.

Bug reports, balance feedback and screenshots of your best (or worst) runs are welcome in this thread or on GitHub. Happy trading! 📈📉
