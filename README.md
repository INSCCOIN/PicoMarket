# PicoMarket for Linux

> [!NOTE]
> You are on **Linux**: PicoMarket as a Linux program for devices with a 480x320 screen. It draws straight to the framebuffer and fills the screen's side margins with live market and portfolio panels. The game itself is V5-Test's; [build and run it](#build-and-run) below.
>
> | Branch | What it is |
> |---|---|
> | [main](https://github.com/insccoin/picomarket/tree/main) | **Stable release.** The version to flash and play. Updated from Release-Test once a build has been tested. |
> | [Release-Test](https://github.com/insccoin/picomarket/tree/Release-Test) | **Next release, being tested.** New gameplay (the bank, the hub menus and F1-F10 keys, 128 stocks / 96 coins / 64 funds) lands here first, then moves to main. |
> | [V3-Test](https://github.com/insccoin/picomarket/tree/V3-Test) | **Look experiment: "Aurora".** A full graphical redesign (new theme, title screen, panels). Branched before the bank, so it has the older 1-9/0 screen keys. |
> | [V4-Test](https://github.com/insccoin/picomarket/tree/V4-Test) | **Look experiment: retro MS-DOS.** Text only, drawn like a DOS program with the 16 PC text-mode colours. Branched before the bank, so it has the older 1-9/0 screen keys. |
> | [V5-Test](https://github.com/insccoin/picomarket/tree/V5-Test) | **Interface redesign** on top of Release-Test (its hub menus came from here): a status bar, a side-panel order ticket, command-line help, help per screen and a first-game tour. |
> | **Linux** (this branch) | **Linux version** of V5-Test for 480x320 screens: framebuffer graphics, side panels in the margins, keyboard from the terminal, saves next to the program. |

![PicoMarket on a 480x320 Linux screen](docs/screens/linux_portfolio.png)

*The Me hub on a 480x320 screen: the game in the middle, the market panel
on the left and your panel on the right.*

## The Linux version

The same game as the PicoCalc (V5-Test), built as an ordinary Linux
program for small Linux devices with a **480x320** screen.

- **The screen.** It draws to the Linux framebuffer (`/dev/fb0`). The
  game's 320x320 picture sits in the middle; on a 480x320 screen that leaves
  80 pixels each side for the side panels. Other sizes work too: the game
  is centred and the panels appear when the margins are wide enough
  (at least 78 pixels).
- **The side panels** update about twice a second, in the theme's colours.
  Choose what each shows in **Settings > Side panels** (the last section;
  it only appears when the screen has room). The choices:
  - **Market** (left by default): the PX index and its day change, the six
    biggest gainers and losers, the economic phase, policy rate and 10-year
    yield.
  - **You** (right by default): net worth, today's change, cash, total
    return, up to 14 of your biggest holdings with their P&L, and your bank
    deposits and debt.
  - **Movers:** the 11 biggest gainers and 11 biggest losers today.
  - **Holdings:** up to 24 of your positions, biggest first, with their P&L.
  - **Watchlist:** each watched asset with its day change and price.
  - **Crypto:** the crypto index, bull or bear market, and every coin's day
    change.
  - **Economy:** the cycle phase and days left, GDP, inflation,
    unemployment, policy rate, 2y and 10y yields, the high-yield spread, an
    inverted curve, the next expected rate move and market mood.
  - **Off:** leaves that margin blank.

  Changes show at once, so you can watch them while in Settings. They are
  saved in `settings.config` as `side_left` and `side_right`. On the main
  menu the panels show only the name.
- **The keyboard** is read from the terminal the program is started in, so
  any keyboard on the device works.
- **Saves** go to a `PicoMarket/` folder next to the program, with the same
  files the PicoCalc keeps on its SD card. Messages in the game still say
  "SD card": on Linux that means this folder.
- **No sound.** The CPU-speed settings do nothing (Linux runs the clock).

## Build and run

You need a C compiler and `make`; nothing else.

```
cd platform/linux
make
./picomarket
```

Run it from a **text console on the device itself** (Ctrl-Alt-F2, or log
in without a desktop). It does not work inside a desktop terminal window or
over SSH: the picture goes to the framebuffer, not to the terminal. While
it runs, the console's cursor and text are switched off; they come back
when it quits.

| Setting | What it does |
|---|---|
| `PICOMARKET_FB=/dev/fb1` | Use another framebuffer (default `/dev/fb0`) |
| `PICOMARKET_DIR=/path` | Keep saves there instead of `PicoMarket/` next to the program |
| `./picomarket --help` | Show these |

For example: `PICOMARKET_FB=/dev/fb1 PICOMARKET_DIR=~/pm ./picomarket`

### Keys

The PicoCalc's keys, from a normal keyboard: arrows, Enter, Esc, Tab,
Backspace, Home/End/PgUp/PgDn, the number keys for the hubs and **F1-F10**.
Both xterm-style and Linux-console key codes are understood. See
[Controls](#controls) for what each does.

**Ctrl-Q** (or Ctrl-C) quits. The game is saved to the autosave first.

### Saves

```
PicoMarket/
  autosave.txt        the autosave (also written on quit)
  save1.txt .. save8.txt
  settings.config
  trades.csv, networth.csv   (if the trade journal is on)
  Challenges/         your own scenarios and challenges
```

These are the same files as on the PicoCalc's SD card: copy them across
either way to carry a game between the two.

### If it doesn't start

| Message | Fix |
|---|---|
| `can't open /dev/fb0: Permission denied` | Add yourself to the video group: `sudo usermod -aG video $USER`, log out and in again (or run with `sudo`) |
| `can't open /dev/fb0: No such file or directory` | The device has no framebuffer there: check `ls /dev/fb*` and set `PICOMARKET_FB` |
| `N-bit framebuffer not supported` | 16, 24 and 32-bit framebuffers work; switch the display mode (e.g. `fbset -depth 16`) |
| Picture doesn't show, only text | You're in a desktop terminal or SSH session: run it from the device's console |

### Source

The game code is shared with the PicoCalc build (`src/`). The Linux part is
one file, [`platform/linux/main.c`](platform/linux/main.c): the framebuffer
output and side panels, the terminal keyboard, and saves in the folder. The
PicoCalc firmware and the desktop test harness still build from this branch
as before (see below).

## About PicoMarket

A real-time stock and crypto market simulator for the
[ClockworkPi PicoCalc](https://www.clockworkpi.com/picocalc), written in C
for the Raspberry Pi **Pico 2 / Pico 2 W** (RP2350).

You trade alongside up to 64 AI funds, a crowd of retail traders and a
market maker, all using one shared order book. Prices move with order flow,
company news, quarterly earnings, dividends, the economic cycle (GDP,
inflation, central-bank rates) and a separate crypto boom/bust cycle.

| | | |
|---|---|---|
| ![menu](docs/screens/00_menu.png) | ![market](docs/screens/02_market.png) | ![asset](docs/screens/03_asset.png) |
| ![ticket](docs/screens/04_ticket.png) | ![portfolio](docs/screens/06_portfolio.png) | ![brokers](docs/screens/11_brokers.png) |
| ![chart](docs/screens/24_chart.png) | ![options](docs/screens/26_options.png) | ![settings](docs/screens/21_settings.png) |
| ![options in portfolio](docs/screens/27_portfolio_opts.png) | ![green theme](docs/screens/30_green_theme.png) | ![light theme](docs/screens/33_light_theme.png) |
| ![scenarios and challenges](docs/screens/40_settings.png) | ![synthwave theme](docs/screens/42_market_nocrypto.png) | ![economy](docs/screens/43_economy.png) |
| ![heatmap](docs/screens/44_heatmap.png) | ![bond heatmap](docs/screens/45_heatmap_bonds.png) | |

### Version 5: a new interface

V5 keeps the Release-Test game and redesigns how you move around it.

- **Hubs.** Screens are grouped under eight keys. Press a hub's key again to
  step through its pages, listed at the right of the tab bar.

  | Key | Hub | Pages |
  |---|---|---|
  | `1` | Market | List, Heatmap |
  | `2` | Asset | Quote, Chart |
  | `3` | Me | Portfolio, Orders, Trade review |
  | `4` | World | News, Economy, Brokers |
  | `5` | Desk | Futures & FX, Log |
  | `6` | Options | The option chain of the selected stock |
  | `7` | Bank | Three banks: deposits, loans, credit |
  | `0` | Save | Save slots |

- **Status bar** on every screen: net worth, cash, bank loan and grade, short
  margin, term deposits and the index. It turns amber or red as risk rises.
- **Order ticket** on the right half of the screen. The left half keeps the
  price, a 20-day chart and the order book in view. The ticket shows the
  estimated fill, slippage, fee and your cash after the trade.
- **Command-line help.** The line above shows how to use the command you are
  typing and the tickers that match. `Tab` completes either.
- **Price flashes.** A price turns green or red on the tick it moves.
- **F1 help for the screen you are on.** `F1` again goes back.
- **First-game tour** in five steps. Type `tour` to see it again.

## Features

- **Scenarios and challenges** (main menu > Scenarios & challenges).
  - Five fixed **scenarios**, each a world set up for one goal:
    - **Rate shock:** hot inflation, an inverted yield curve and a central
      bank about to hike. Finish the year ahead of the index fund (MKT)
      while keeping 75% of your net worth invested (T-bills don't count).
    - **Crypto winter:** the top of a crypto boom, with 90% of your money
      already in coins. Still have 70% of your starting money after a year.
    - **Bankrupt-or-bust:** a recession on the way and eight companies
      deep in debt. Make 10% of your starting money on short sales within
      a year.
    - **Small account:** start with $1,000 and reach $100,000 within two
      years.
    - **Beat the funds:** finish the year in the top 3 of the AI broker
      league.
  - **Challenges** are generated from a six-digit code: it picks the world,
    a goal (reach a net worth, finish above one, beat the index, profit
    from shorts, a league place or a win rate), a time limit of 3, 6 or 12
    months, and sometimes a rule (no shorting, no crypto, no options, no
    futures, stocks and funds only, or a floor your net worth must never
    fall below). The same code gives everyone the same challenge.
  - `F6` (or `goal`) shows the goal, the time left and your progress. The
    goal is checked after every close. When it is won or lost, the clock
    stops and the result is shown; you can keep playing the world after.
  - Wins, attempts and your best return in each scenario are kept in
    `records.txt` on the SD card. A result is unranked, and not recorded,
    if admin commands were used.
- **Your own scenarios and challenges** (up to 64), made on the device.
  - **+ Create your own** opens an editor: type (scenario or challenge),
    name, a description, the world (seed, starting cash, stocks, coins, AI
    funds), the goal and its target, a time limit of 1 to 24 months and the
    rules (no shorting, crypto, options or futures, a share that must stay
    invested, a floor). A scenario also sets starting conditions: the
    economy's phase, the policy rate, inflation, the yield curve, a crypto
    boom or bust, how many companies are deep in debt, and how much of your
    cash starts in coins.
  - **C** copies any scenario, built-in or your own, as a starting point.
    **S** on the goal screen saves the game you're playing, including a
    random challenge, as one of your own. **E** edits, **D** deletes.
  - They are saved as plain text, `NAME.scn` (scenario) or `NAME.chal`
    (challenge), in `PicoMarket/Challenges/`. You can write or edit them on
    a PC too. Each file keeps its own record of tries, wins and best return.
  - **Share codes:** **S** in the picker shows a 24-character code such as
    `AA87W-USECA-WWNAA-JAGAR-AQH6`. Older 23-character codes still work. Typed into the Code line, it starts the
    same scenario anywhere. A code carries everything except the name and
    description.
- **Worlds generated from a seed.** You choose 0–128 companies across 10
  sectors, 0–96 coins (including a $1 stablecoin) and 0–64 AI brokers. The
  same seed and settings always produce the same world. Each AI fund holds up
  to 32 positions at a time; your own portfolio has no such limit.
- **Bonds and the yield curve.** Seven bond funds trade beside the stocks
  (new games; older saves keep their three):
  - **BILL:** 3-month T-bills. Yields just under the policy rate and
    barely moves.
  - **GOV2** and **GOV10:** 2-year and 10-year government bonds.
  - **GOV30:** 30-year government bonds. A term premium over the 10-year,
    and the most rate-sensitive fund.
  - **HYLD:** corporate high-yield. Pays a credit spread and suffers when
    spreads widen.
  - **INFL:** inflation-linked. Pays the real yield plus inflation, so it
    gains when inflation runs hot.
  - **MUNI:** municipal bonds. Yields less, but its interest is free of the
    profit tax.

  Each pays interest monthly. When yields rise, prices fall,
  and longer-dated bonds fall more. The 2-year yield follows the central
  bank's policy rate. The 10-year yield follows expected inflation plus a
  term premium. Late in an expansion, the curve can invert (10-year below
  2-year), and a contraction often follows. High-yield spreads widen when
  credit is strained. The Economy screen shows both yields and flags an
  inversion; the market list has a BONDS filter. Bonds can be turned off in
  Settings.
- **Rate-sensitive stocks.** Stock values are discounted by the 10-year
  yield. Fast-growing companies lose much more value when rates rise than
  steady ones do, and heavily indebted companies suffer when credit
  spreads widen.
- **Index funds (ETFs).** MKT holds every stock; XTEC, XHLT, XFIN and
  the rest each hold one sector (made for any sector with two or more
  companies). They move with the value-weighted price of what they hold
  and pass on the dividends they collect each month. Use them to buy the
  whole market or hedge a single stock. The T filter on the market list
  has an ETFS view, and they can be turned off in Settings.
- **Portfolio analytics.** Press `A` on the Portfolio screen for stock
  and crypto beta, gross exposure, bond share, the biggest pieces of your
  portfolio by sector, maximum drawdown and Sharpe ratio. It also shows
  what a 1% rise in rates and a 10% fall in stocks would cost you, using
  each bond's duration and each company's rate sensitivity.
- **Economy views.** Press `V` on the Economy screen to switch between
  sectors, a chart of the 2-year and 10-year yields (inverted stretches
  shaded) and a calendar. The calendar lists the next 63 trading days of
  rate decisions, jobs reports, earnings, dividends, bond interest, coin
  unlocks, halvings, burns and option expiries.
- **A livelier market.**
  - **Crashes and recoveries.** Recessions and credit stress still hurt,
    but less than before, and markets tend to recover as the cycle turns.
  - **Sector rotation.** Different sectors lead in each phase of the cycle:
    growth early, defensives late and in contractions.
  - **After earnings.** A beat or a miss keeps drifting the same way for a
    few weeks. Companies raise or cut their outlook, and cash-rich ones buy
    back shares.
  - **Rate meetings.** A few days before each decision, the news says what
    markets expect. Sometimes the bank surprises them, and stocks gap,
    growth stocks most.
  - **Contagion.** A bankruptcy knocks the rest of its sector and widens
    credit spreads. A stablecoin losing its peg drags all of crypto down.
  - **Index changes.** New listings join MKT a week after their IPO.
    Companies in a debt crisis are dropped and rejoin after a rescue. Each
    change moves the stock.
  - **Flash crashes.** About once a year and a half, the stock market drops
    4-9% in an hour, spreads widen and the book thins, and most of the drop
    comes back the next hour.
  - **Inflation.** Cash loses value as prices rise. The Portfolio screen
    shows your real return (after inflation) next to the drawdown.
  - **AI funds with lasting skill.** Each fund has a skill level. Skilled
    funds read value and earnings drift and cut losers sooner. Each quarter,
    money flows into the best performers and out of the worst.
- **News that explains itself.** After a rate decision, a news item says
  how growth stocks, steady stocks and 10-year bonds reacted. After any
  day the market moves 1.5% or more, it says why (yields, recession
  fears, growth hopes) and which sector led.
- **Sorting both ways.** `O` on the market list cycles the sorts (day %,
  20-day %, dollar volume, market cap, price); each one runs high-to-low
  first, then low-to-high on the next press.
- **Dividend reinvestment.** Settings > Reinvest dividends: off, stocks
  (and index funds), bond funds or everything. Like a broker's dividend
  plan, payouts buy more of what paid them at the price after the payout,
  with no commission or slippage, down to fractions of a share. Bond funds
  trade in whole units, so their interest is set aside (kept in your cash,
  remembered in the save) until it adds up to a full unit.
- **Colour-blind charts.** Settings > Chart colours: standard, hollow up
  candles, or colour-blind (blue up / orange down with hollow up candles
  and a light 50-day average) on the big chart.
- **CPU speed.** Settings > System > CPU speed: 125, 150 (stock), 200,
  250, 276 or 300 MHz. The core voltage and the flash chip's clock divider
  are set to match (up to 1.30 V at 300 MHz, flash kept at 100 MHz or
  less), and the screen, SD card and keyboard buses keep their usual
  speeds. **Dynamic CPU speed** runs at 150 MHz most of the time and
  boosts to the chosen speed only when it's needed: while the clock runs
  at x8 or faster, and for a few seconds around saves, loads and new
  worlds. Speeds above 150 MHz are overclocking: they run warmer and use
  the battery faster. If a speed is unstable on your board, set
  `cpu_mhz=150` in `settings.config` on a PC. A dot at the right end of
  the header shows the CPU: red at 200 MHz or less, yellow at 250 MHz and
  up, green while a dynamic boost is active.
- **Four fonts.** Settings > Look > Font: Spleen (the default), Tamzen
  (thin strokes, a classic terminal look), Gohu (compact letters with more
  space between lines) or Crisp (sharp and even, converted from Terminus
  Font). All are 6x12 pixels, so every screen keeps its layout, and Bold
  text works with any of them. Licences are in `FONT_LICENSE`.
- **Fractional shares.** Stocks and index funds trade down to 0.001 of a
  share and coins down to 0.0001 (`buy NOVA 2.5`, `buy NOVA $100`, or type
  a decimal in the order ticket). Bond funds trade in whole units only.
  The order ticket still suggests whole shares.
  Selling or covering all of a holding always closes it completely, even
  a sliver smaller than the smallest trade (left by reinvested dividends,
  say), so no 0.0001s are left behind. A sliver shows as `<0.001`.
- **More realistic prices.** Volatility comes in streaks: calm spells and
  turbulent ones. Stocks in the same sector move together. Prices can drift
  away from fair value for long periods, and short-term momentum fades, so
  moves are harder to predict.
- **Crypto with its own life.** Each coin has its own hype cycle on top of
  the shared crypto mood. Token unlocks are announced ten days ahead, then
  release new supply. Layer-1 coins have halvings, and payment and DeFi
  tokens burn supply. The stablecoin can lose its peg in a panic and drift
  back over the following days.
- **Price limits.** A stock that closes above 1000 splits 10-for-1. A coin
  above 50000 redenominates 10-for-1, and one below 0.0001 gives 1 new coin
  for 100 old. Your shares, average costs, orders and options are adjusted
  to match, so the value of what you hold does not change.
- **World size in Settings.** The NEW WORLDS section sets the default number
  of stocks, coins and AI brokers for new games.
- **Compact history.** Each day's price bar is packed into 6 bytes, so 242
  assets with 200 days of history fit in RAM. Saves are smaller and quicker
  to write. Older saves still load: their history and fund holdings are
  converted (a fund that held more than 32 positions keeps its 32 largest,
  and the rest become cash at the day's price).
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
- **Banks (hub 7).** Three banks, new each game, each tied to a Finance
  stock or an ETF and setting its own rates. Deposits have no term: cash
  stays in, earning interest, until you withdraw it. Borrow on a floating
  credit line or take up to four fixed-rate term loans of 1 to 360 months,
  paid monthly, yearly or at the end. A bank whose asset slumps gets
  stressed and stops lending; if its stock is delisted the bank fails and
  only $250,000 of a deposit is safe. Your credit grade, AAA to CCC, sets the
  spread and limit. See [COMMANDS.md](COMMANDS.md#bank).
- **AI brokers.** Each one runs a strategy: value, momentum, mean
  reversion, news, income, macro rotation, crypto hype, whale or index.
  A league table ranks them against you. Funds that blow up are replaced.
- **Options.** Press `O` on a stock for its option chain: calls and puts
  at seven strikes, three expiries (every 21 trading days), priced with
  Black-Scholes from the stock's volatility and the policy rate. One
  contract covers 100 shares. Buy, sell back from the portfolio, or hold to
  expiry, when options in the money are paid out in cash.
- **Companies come and go.** Indebted or loss-making companies can hit a
  debt crisis. They are then rescued (shareholders diluted) or go bankrupt
  (shares cancelled, shorts keep their gains). Others are bought out at a
  premium. New companies IPO into the freed slots, often priced to pop.
- **Big chart.** Press `G` on an asset for a full-screen chart with
  candles, volume bars, 20/50-day moving averages and a cursor that reads
  out each day's open, high, low, close and volume.
- **Trade sounds** through the PicoCalc's speakers when your orders fill.
- **10 main screens** on the number keys: Market, Asset (candles or line
  chart, fundamentals, live book), Portfolio, News, Log/tape, Orders,
  Brokers, Economy, Saves, Help. Further views open from them: the
  heatmap, futures and currencies, the big chart, the option chain,
  portfolio analytics and the trade review.
- **Command line.** Press `:`, then type something like
  `buy NOVA 100 @ 41.5 gtc sl 38 tp 50` or `sell NOVA all trail 8`.
- **Real time with pause.** Sixteen speeds from x0.25 to x100, then MAX.
  x1 is one game hour every 2 real seconds. For any other rate, type
  `speed x7` or `speed 3s` (3 real seconds per game hour). While paused,
  `.` steps 1 hour, `F2` 1 trading day and `F3` 1 trading week. You can
  also type `step 6h`, `step 2d` or `step 1w`. The clock and steps stop
  when a stop fires, an alert triggers or you get a margin call.
- **Market list views.** `V` on the Market screen switches between four
  views, also settable in Settings > Look:
  - **Compact:** price, day %, 20-day %, volume, position, sparkline.
  - **Prices:** open, high, low, bid and ask.
  - **Value:** market cap, P/E, yield, 52-day low-high and your profit or loss.
  - **Big text:** ticker, price and day % at double size.
- **A polished interface.** A title screen with a candlestick backdrop
  and a menu card; a header with a logo badge and a clock pill (orange
  when paused); pill-shaped tabs; key hints drawn as keycaps; section
  bands with hairlines, selection bars with an accent edge, and the order
  ticket as a modal card with a shadow and a buy/sell colour band.
- **Heatmap** (`Q` on Market, or `heat`). Every stock is a tile sized by
  market cap and grouped by sector, coloured by day % in nine shades from
  deep red to bright green. Each sector's header shows its average move.
  `V` switches to 20-day or 60-day %. `T` cycles through stocks, crypto
  and bonds (government and credit funds, with yield and duration for the
  selected one); views turned off in Settings are skipped. The colour
  scale suits each view: wider for crypto, narrower for bonds. The arrows
  and `Enter` open a tile. A yellow dot marks what you hold.
- **Futures and currencies** (`F4`, or `fut`). These are futures on the PX
  index, crude oil and gold, plus EUR/USD, GBP/USD, USD/JPY and AUD/USD.
  - A future is priced as spot carried to expiry, so it can sit in
    contango or backwardation. Oil shocks move energy stocks too.
  - Positions settle to cash at every close and expire every 21 trading
    days. They roll into the next month unless you turn that off in
    Settings.
  - Each central bank sets its own rate. A currency gains when its rate
    rises against the US rate, and the higher-yielding side of a pair
    earns the gap every day (carry).
  - Positions hold margin against your cash. Fall below 75% of it and they
    are closed.
  - Trade with `B`/`S`/`X` and `[` `]` for lot size, or type `buy OIL 2`,
    `sell EURUSD 5000` or `close PX`. `close all` includes them.
- **Rumours and insider tips.**
  - A RUMOUR is public. The market prices in part of it, and about a third
    come true.
  - A TIP reaches only you and is usually right. Trading on a true tip
    and profiting is insider dealing: regulators may open a probe, and most
    probes end in a fine of twice the profit plus $5,000. Turn both off in
    Settings > Features.
- **Profit tax** (off by default; Settings > Tax).
  - Realized gains are taxed at a short-term rate (default 20%), or at a
    long-term rate (default 10%) once the position was held for a set
    number of trading days (default 252; 0 turns the long-term rate off).
    The holding time is counted from when the position was opened.
  - Losses are kept and offset later gains.
  - Pay **on each sale**, or **once a year**: one bill at the year's last
    close, where losses offset gains and a net loss carries forward.
  - Dividends and cash interest can be taxed too, at the short-term rate.
  - Stocks, coins, funds, options, futures and currencies are all taxed.
  - Tax payments show as TAX in the Log. The trade review shows tax paid,
    the bill so far this year and losses waiting to be used.
- **Trade review** (`R` on Portfolio, or `review`). Every round trip,
  from open to flat, is counted. The page shows win rate, average hold,
  average win and loss, profit factor, expectancy, fines, the five best,
  worst and most recent trades, and your longest-held open positions.
- **Saves on the SD card**, as readable text files (see below). There are
  eight slots plus an autosave.
- **Settings** (main menu only), in sections you can jump between with
  PgUp/PgDn:
  - **Features**, which can be switched off even in a game in progress:
    options, crypto (hidden everywhere), short selling, stop/trailing/TWAP
    orders, IPOs, bankruptcies, takeovers, surprise news, earnings and
    dividends, the AI broker leaderboard, and stock splits. With splits off,
    prices run free and big ones print as 1.23M.
  - **Rules:** trading fees (percent, none, or a flat 5 per trade) and
    market volatility (calm, normal or chaotic).
  - **New games:** starting cash (10,000 to 1,000,000, or Custom: any amount
    from 100 to 1,000,000,000, typed with the number keys or stepped 1-2-5
    with Left/Right) and world size. The New Game screen takes a typed
    amount too.
  - **Saving:** autosave interval, autosave on leaving to the menu,
    overwrite confirmation, quick-save slot.
  - **Trade journal:** writes `trades.csv` and `networth.csv` for a
    spreadsheet. Choose what is recorded (trades, options, daily net worth,
    dividends and events) and how often the files are written (every day,
    week, month, or only on save).
  - **Look:** 12 colour themes (Midnight, Amber terminal, Phosphor,
    Daylight, High contrast, Ocean, Synthwave, Paper, Graphite, Solarized,
    Retro blue, Forest), each with its own tuned up/down colours; accent
    colour, up/down colours (including colour-blind blue/orange), bold
    text, tab bar top or bottom, boxed panels.
  - **Numbers and dates:** currency symbol ($ € £ ¥ ₹ ₿ ₩ P$, cosmetic
    only), full or short big numbers, money and price decimals, and a date
    shown as month/year, day number or hidden.
  - **Header bar:** choose any of date, speed, cash, equity, today's profit
    and total return.
  - **Sound:** a master switch and volume, with separate switches for your
    trades, order fills, alerts and stops, news about what you hold, the
    closing bell, bankruptcies, and quiet ticks at the end of each week,
    month and year.
  - **Controls:** starting speed, auto-pause, arrow-key repeat speed.
- **Earnings calendar.** The Economy tab lists the next stocks to report.
- **Admin sandbox.** `F10` opens a menu of every admin command with fields
  to fill in. Or press `/` and type it: `/cash 5k`, `/give
  AAPL 100`, `/bank 2 rate dep 6`. `/help` opens the Help pages that list
  them all. Each command used is logged in News and
  counted on the Saves screen.
  - **Market and time:** `crash`/`boom [PCT]`, `news TK|sector|market|crypto
    PCT`, `pump`/`dump TK PCT`, `price TK P`, `vol TK PCT`, `halt TK [HRS]`,
    `unhalt TK`, `phase expansion|peak|contraction|trough|recovery`,
    `rate PCT`, `freeze` (prices and orders stand still), `skip DAYS`,
    `day N`.
  - **Corporate:** `ipo`, `takeover TK [PCT]`, `split TK 3` or `split TK
    1:10`, `dividend TK AMT`, `crisis TK`, `earnings TK`, `bankrupt TK`,
    `rename TK NEW [Name]`.
  - **You and the brokers:** `cash N`, `give TK QTY` (negative = short),
    `clear`, `undo` (your last trade), `resetstats`, `broker add
    [strategy]`, `broker NAME cash N`, `broker NAME remove`.
  - **The banks:** `banks`, `bank N rate dep|loan PCT`, `bank N tie TK`,
    `bank N fail`, `loan AMT [N]`, `deposit AMT [N]`, `tloan AMT TERM
    [monthly|yearly] [N]`, `credit GRADE`, `forgive [all|lines|N]`,
    `freeloans`, `loancall`, `bankreset`.
  - **Utility:** `fair [TK]`, `reveal`, `nomargin`, `freetrade`, `log`.

## Controls

The bottom bar always shows your net worth, cash, any bank loan and its
grade, your short margin and the index. Warnings and messages cover it for a
few seconds. A new player gets a five-step tour there (`tour` toggles it).

The order ticket opens as the right half of the screen; the left half keeps
the price, a 20-day chart and the order book in view, and the ticket shows the
estimated fill, slippage, fee and your cash after the trade.

| Key | Action |
|---|---|
| `Space` | Pause or resume the clock |
| `+` / `-` | Speed up or slow down (x0.25 … x100, MAX) |
| `.` `F2` `F3` | While paused: step 1 hour, 1 trading day, 1 trading week |
| `V` | On Market: compact, prices, value or big-text view |
| `Q` | On Market: heatmap |
| `F4` | Futures & currencies |
| `R` | On Portfolio: trade review |
| `1`…`7`, `0` | Hubs: 1 Market (list, heatmap), 2 Asset (quote, chart), 3 Me (portfolio, orders, review), 4 World (news, economy, brokers), 5 Desk (futures & FX, log), 6 Options (on the open stock), 7 Bank, 0 Saves. The same number again steps through the hub's pages. `Esc` returns to Market |
| `F1` | Help for the screen you are on (`F1` again goes back); `Esc` there lists every topic |
| `F7` `F8` `F9` | Heatmap, full chart, option chain |
| `F10` | Admin menu: `←`/`→` group, `↑`/`↓` command (or type its first letter), `Enter` to fill in its values, `Enter` again runs it |
| `↑` `↓` `Enter` | Move through lists and open items |
| `B` `S` `H` `C` | Buy, sell, short or cover the selected asset |
| `:` or `Tab` | Open the command line (`help` lists commands, `help CMD` explains one). `Tab` there completes commands and tickers |
| `/` | Command line for an admin command (`/cash 5k`) |
| `↑` `↓` on the command line | Recall the last 16 commands |
| `F5` | Quick-save (slot chosen in Settings) |
| `F6` | Scenario or challenge goal and progress |
| `G` / `O` | On an asset: full-screen chart / option chain |
| `M` | Main menu |

The in-game Help screen (`F1`) explains orders, margin, options and every
command.

## SD card

Everything the game keeps lives in a `PicoMarket` folder at the root of the
card (FAT32 or exFAT). The folder is created on first use.

```
PicoMarket/
  settings.config     settings, key=value with comments
  trades.csv          trade journal (when switched on in Settings)
  networth.csv        one row per trading day (trade journal)
  records.txt         scenario and challenge results
  Challenges/         your own scenarios (NAME.scn) and challenges (NAME.chal)
  autosave.txt        autosave
  save1.txt … save8.txt
```

Saves are plain text. Every field of the world is written by name, in
sections such as `[asset 3]` and `[account 0]`, so you can read a save on a
PC. The last line is a checksum: if you edit a file it still loads, but the
game tells you it was changed. Without a card the game still plays, but
saving is disabled. Insert a card and press `R` on the Saves screen.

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

If something doesn't work, flash `dist/picomarket_diag.uf2`. This hardware
check:

1. Fills the screen red, then green, then runs numbered checks.
2. Reports whether it found the SD card, and plays a short beep.
3. Shows the code of each key you press.

Pinout, following ClockworkPi's PicoCalc examples:

- display: SPI1, GP10–15. The driver is the one from CalcIDE: chip-select
  held for a whole transaction, RGB565, blocking SPI.
- SD card: SPI0, GP16–19
- keyboard: I2C1 at 0x1F, GP6/7
- speakers: PWM on GP26/27

Memory use: about 340 KB of code. Of the 512 KB of main RAM, the game state
takes about 407 KB and a 4-bit framebuffer 50 KB, leaving about 17 KB for the
heap (the stack has its own 4 KB bank). The build fails if the heap would drop
below 4 KB.

The full list of typed commands and admin commands is in [COMMANDS.md](COMMANDS.md).

## Desktop harness (tests and screenshots)

The same game code builds on Linux and macOS without any graphics library:

```bash
cd platform/desktop && make
./picomarket_host --selftest                 # engine tests + 500-day soak
./picomarket_host --script ../../tools/shots.txt   # scripted tour, writes PPM screenshots
```

The harness stands in for the SD card with a folder, `sdcard/PicoMarket/`.
Set `PICOMARKET_NOSD=1` to play without a card.

The self-test checks:

- fills and rejects
- walking the book
- limit, stop, trailing, bracket and TWAP orders
- margin calls
- that units are conserved across every account
- realised volatility against each asset's target
- the save/load round trip: loaded state matches exactly, re-saving gives
  an identical file, and edited files are detected
- options: put-call parity, buying, expiry payouts, selling back
- bankruptcy, delisting and the IPO that follows
- the settings file round trip
- determinism (same seed, same world)
- scenarios and challenges: each scenario starts, the same code gives the
  same challenge, rules are enforced, goals are won and lost, and the goal
  survives a save
- your own scenarios: share codes round trip and reject typos, files save,
  load, list and delete, starting conditions apply, and records are kept
  in each file
- the heatmap: `T` cycles stocks, crypto and bonds, skipping views
  turned off in Settings
- the market model: earnings drift and its fading, index removal,
  contagion after a bankruptcy, flash-crash spreads, depth, drop and
  rebound, rate-decision surprises, and the price level after a year of
  inflation (and in the save)
- selling everything: slivers below a lot are sold, partial sales stay
  partial, and limit orders, crypto and covers close out completely
- big worlds (128 stocks, 96 coins, 64 funds): AI fund holdings stay packed
  and capped at 32, a full fund takes no new asset, the 6-byte price bars
  stay within 0.1% (and survive a price that moves 50x), old 23-character
  share codes still decode, and every fund and asset has its own name

## Layout

```
src/                 game: model, simulation, AI brokers, UI (portable C11)
platform/picocalc/   LCD, keyboard, SD card, sound for the PicoCalc
platform/linux/      the Linux program: framebuffer, side panels, terminal keys
third_party/fatfs/   FatFs R0.16 with upstream security patches (via CalcIDE)
platform/desktop/    headless harness for tests and screenshots
tools/               font converter, screenshot scripts
```

## Credits

The fonts are [Spleen](https://github.com/fcambus/spleen) 6x12 by Frederic
Cambus (BSD-2-Clause), Tamzen 6x12, GohuFont by Hugo Chargois (WTFPL) and
Terminus Font by Dimitar Toshkov Zhekov (SIL OFL 1.1, shown in the game as
"Crisp" because "Terminus Font" is a Reserved Font Name). Full licences are
in `FONT_LICENSE`. The SD card uses FatFs by ChaN
(see `third_party/fatfs`), and the LCD and SD drivers come from CalcIDE.
PicoMarket is an original game.
