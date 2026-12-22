# PicoMarket in the browser

> [!NOTE]
> You are on **Web**: the Windows version built to WebAssembly, so it plays in a browser tab with nothing to install. It is the same game and screens as the Windows branch; the page fills the tab and the grid grows with it. A ready-built `picomarket-web.zip` (for itch.io or any web host) is in [`dist/`](dist/), next to the Windows `picomarket.exe` it shares its code with.
>
> | Branch | What it is |
> |---|---|
> | [main](https://github.com/insccoin/picomarket/tree/main) | **Stable release** for the PicoCalc. |
> | [Release-Test](https://github.com/insccoin/picomarket/tree/Release-Test) | **Next PicoCalc release, being tested.** |
> | [V5-Test](https://github.com/insccoin/picomarket/tree/V5-Test) | **Interface redesign** for the PicoCalc. |
> | [Linux](https://github.com/insccoin/picomarket/tree/Linux) | **Linux version** for 480x320 framebuffer screens. |
> | [Windows](https://github.com/insccoin/picomarket/tree/Windows) | **Windows version**, built from Linux: up to 1000 stocks, 500 coins and 500 funds, a year of charts, 1080p and full screen. |
> | **Android** | **Phone version** for Android 11 to 17, in [`platform/android`](platform/android/README.md). |
> | **Web** (this branch) | **Browser version**: the Windows version built with Emscripten. |

![PicoMarket for Windows at 1920x1080](docs/screens/windows_1080p.png)

*At 1920x1080: the game scaled 3x in the middle, your account, holdings and
the news on the left, the market, movers, economy and watchlist on the
right.*

## Download and play

1. Download [`dist/picomarket.exe`](dist/picomarket.exe) (one file, no
   installer, no .NET or other runtime needed; Windows 7 to 11, 64-bit).
2. Put it in a folder of its own and double-click it. Windows SmartScreen
   may warn about an unknown publisher: **More info**, then **Run anyway**.

The window opens at most of the screen's size. **F11** (or **Alt+Enter**)
switches to full screen and back.

## The screen

- **The whole window is the game.** The text grid grows with the window:
  about 160x44 cells at 1080p (each pixel drawn 2x), more in a bigger window.
- Every in-game page uses the extra room: market, asset, chart, portfolio
  (with analytics and the trade review), orders, news, economy (with the
  yield curve and calendar), brokers, futures, log, options, bank, saves,
  help, admin and goals. Settings shows every option at once, in columns.
  The buy/sell ticket opens as a wide dialog with a 60-day chart.
- The title screens (main menu, new game, scenarios) are drawn at the
  PicoCalc's 320x320 and scaled up to fit.

## Sound

The PicoCalc's beeps play through the default Windows sound device
(Settings > Sound turns them on and off and sets the volume).

## Windows Defender

`picomarket.exe` is not code-signed, so Windows SmartScreen or Defender can
flag it as unknown or even as a threat (a false positive that is common for
small unsigned programs built with MinGW). The program carries version
information and a manifest to help with this. If it is still flagged, you can
build it yourself from this branch (see below), or report the file to
Microsoft as a false positive at https://www.microsoft.com/wdsi/filesubmission.

## The mouse

- **Click a tab** to open that page, or a sub-page name on the right to go to it.
- **Click a row** in any list (stocks, portfolio, orders, banks, menus...) to
  select it; click the selected row again to open it (Enter).
- **Scroll wheel** moves up and down, one step a notch. **Right click** is Esc.
- **Charts:** hover a chart to see that day's date, close and change. On the
  big chart (2, then Chart) the hover moves the day cursor; the **wheel zooms**
  around the mouse and **dragging** across it zooms to that span. Esc or
  `[` `]` goes back to the normal ranges.
- **Heatmap:** hovering a tile outlines it and shows its numbers on the info
  line; a click picks it, a second click opens the stock.
- **P on the big chart** saves it as a PNG (`chart-TICKER-dayN.png`, twice
  the screen's size) in the `PicoMarket` save folder.
- In Settings and Help a click picks the item directly; a second click on a
  setting changes it.
- **Every key shown is a button.** The keys on the hint line at the bottom
  (and on the Bank, Options, Admin and scenario screens) are keycaps: click
  `B` to buy, `Ent` to open, `</>` to change a value, `Esc` to go back.
- **The right end of the hint line** has the rest: `F12` Actions, `F1` help,
  `F2` next day, `F5` quick save, `M` the main menu, `Spc` to start or stop
  the clock and `+` `-` for the speed. The orange PAUSE badge in the header
  starts and stops the clock too.
- **Actions (F12)** is the command line as menus, so nothing needs typing:
  pick a group (Trade, Bank, Game, Go to), a command, then set each value
  with `<` `>` (click them or press Left/Right): numbers step 1, 2, 5, 10,
  20, 50 ... up to `all`, tickers go through the assets, banks and slots
  through their list. **Run** does it. The Bank's `D` `W` `L` `T` `R` keys
  open it at deposit, withdraw, credit line, term loan and repay. The admin
  menu (F10) works the same way.
- **Trade ticket:** click a row to pick it, `<` `>` to change it, `-` `+`
  beside the quantity to step it (1, 2, 5, 10 ...), and SEND ORDER.
- **Options** and **New game** amounts step the same way with `-` `+`.
- Clicking anywhere else never types into an open entry: clicking a tab
  closes the entry and goes to that page.
- Everything works from the keyboard alone too: every button has its key,
  and you can still type commands and amounts. Only a few things are text by
  nature and need a keyboard: a scenario's name and description, a share
  code someone sent you, and the admin rename command.

## Numbers

On the big screen, money, prices and percentages are written out in full
($1,234,567,890, +1,234%). Bigger amounts use K, M, B, T, Qa (quadrillion),
Qi (quintillion) and Sx (sextillion). The fastest clock speed is x100.

## Keys

| Key | |
|---|---|
| Arrows, Enter, Esc, Tab, Backspace, Delete, Home/End, PgUp/PgDn | as on the PicoCalc |
| F1 to F10 | the same as on the PicoCalc (F1 help, F10 admin menu) |
| **F11** or **Alt+Enter** | full screen on and off |
| **Ctrl+Q**, or closing the window | save and quit (the game autosaves) |

## Saves

Saves go to a `PicoMarket` folder next to `picomarket.exe`, created on the
first run: `save1.txt` … `save8.txt`, the autosave, `settings.config` and
`Challenges\`. Saves from the PicoCalc or the Linux version load here: copy
them into that folder. To keep saves somewhere else, set the
`PICOMARKET_DIR` environment variable.

## Bigger worlds and longer charts

As on the Linux branch: worlds of up to 1000 stocks, 500 coins and 500 AI
funds, 25-character share codes (24- and 23-character ones still work), and
400 days of history with charts to 30d, 90d, 180d and 1y.

## Play in the browser

[`dist/picomarket-web.zip`](dist/picomarket-web.zip) holds `index.html`,
`index.js` and `index.wasm` (about 240 kB zipped). Unzip it on any web
server, or upload the zip to itch.io as an HTML game ("This file will be
played in the browser"; an embed of about 1280x800 with the fullscreen
button on works well). Opening `index.html` straight from the disk does not
work: browsers only load WebAssembly from a web server (`make serve` below
runs one).

- **Keys and mouse** work as on Windows; right-click is Esc. **F11** or
  **Alt+Enter** is full screen. Ctrl and Cmd shortcuts are left to the
  browser. F1, F5 and F12 are taken by the game (some browsers keep F12
  for their tools; the footer's F12 and M work by mouse).
- **Saves** stay in the browser (IndexedDB) between visits, for that site
  only; clearing the site's data deletes them. The game also autosaves when
  you leave the tab.
- **Files** (the small button at the bottom right) lists your saves, chart
  PNGs and trade-journal CSVs; click one to download it.
- **Sound** starts after the first key or click (a browser rule).
- A tab in the background is slowed down by the browser, so the market
  crawls while you are away.

Build it with [Emscripten](https://emscripten.org/docs/getting_started/downloads.html):

```bash
cd platform/web
make            # build/index.html, index.js, index.wasm
make dist       # and zip them to dist/picomarket-web.zip
make serve      # try it at http://localhost:8000
```

The browser part is [`platform/web/main.c`](platform/web/main.c) (canvas,
keys, mouse, Web Audio and the IndexedDB folder) and
[`platform/web/shell.html`](platform/web/shell.html) (the page and the Files
list); the picture itself is the Windows build's
[`platform/windows/view.c`](platform/windows/view.c).

## Build it yourself

With [MSYS2](https://www.msys2.org/) on Windows
(`pacman -S mingw-w64-x86_64-gcc make`), or MinGW-w64 on Linux
(`apt install gcc-mingw-w64-x86-64`):

```bash
cd platform/windows
make            # picomarket.exe
make dist       # and copy it to dist/
```

The Windows part is [`platform/windows/main.c`](platform/windows/main.c)
(the window, keys, full screen and files) and
[`platform/windows/view.c`](platform/windows/view.c) (the grid size and
the scaled picture). `make viewtest` builds a Linux program that draws the same
picture to a PPM file, for checking layouts without Windows.

## About PicoMarket

A real-time stock and crypto market simulator for the
[ClockworkPi PicoCalc](https://www.clockworkpi.com/picocalc), written in C
for the Raspberry Pi **Pico 2 / Pico 2 W** (RP2350).

You trade alongside up to 500 AI funds, a crowd of retail traders and a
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
  | `7` | Bank | Eight banks: deposits, loans, credit |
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
    `records.txt` in the save folder. A result is unranked, and not recorded,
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
  - **Share codes:** **S** in the picker shows a 25-character code. Older 24- and
    23-character codes still work. Typed into the Code line, it starts the
    same scenario anywhere. A code carries everything except the name and
    description.
- **Worlds generated from a seed.** You choose 0–1000 companies across 10
  sectors, 0–500 coins (including a $1 stablecoin) and 0–500 AI brokers. The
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
- **Compact history.** Each day's price bar is packed into 6 bytes, so 1500
  assets with 400 days of history stay small. Saves are smaller and quicker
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
- **Banks (hub 7).** Eight banks, new each game, each tied to a Finance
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
- **Real time with pause.** Fifteen speeds from x0.25 to x100.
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
- **Saves next to the program**, as readable text files (see below). There are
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
  - **Trade journal:** writes three CSV files for a spreadsheet:
    `journal_trades.csv` (every fill with the asset's name and sector,
    position and average cost afterwards, realized P&L and P&L %, cash and
    equity after), `journal_events.csv` (dividends, splits, fees, taxes,
    fines, bank deposits and withdrawals, loans and repayments, credit
    changes, bank failures, scenario results) and `journal_daily.csv` (net
    worth and its parts, day P&L, return against the PX index, trades, fees
    and interest). Dates are ISO (year 1 is 2001) so spreadsheets read them
    as dates. Choose what is recorded and how often the files are written
    (every day, week, month, or only on save).
  - **Text size (Windows):** Smallest, Small, Normal, Large or Largest.
    Smaller text fits more columns and rows in the window; bigger text is
    easier to read. Normal is pixel-sharp; the other sizes are smoothed.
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
| `+` / `-` | Speed up or slow down (x0.25 … x100) |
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

## Save files

Everything the game keeps lives in a `PicoMarket` folder next to
`picomarket.exe`. The folder is created on first use.

```
PicoMarket/
  settings.config     settings, key=value with comments
  journal_trades.csv  trade journal: every fill (when switched on in Settings)
  journal_events.csv  trade journal: dividends, bank, loans, taxes, results
  journal_daily.csv   trade journal: one row per trading day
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
- big worlds (1000 stocks, 500 coins, 500 funds): AI fund holdings stay packed
  and capped at 32, a full fund takes no new asset, the 6-byte price bars
  stay within 0.1% (and survive a price that moves 50x), old 23-character
  share codes still decode, and every fund and asset has its own name

## Layout

```
src/                 game: model, simulation, AI brokers, UI (portable C11)
platform/windows/    the Windows program: window, scaling, full screen
platform/desktop/    headless harness for tests and screenshots
tools/               font converter, screenshot scripts
```

## Credits

The fonts are [Spleen](https://github.com/fcambus/spleen) 6x12 by Frederic
Cambus (BSD-2-Clause), Tamzen 6x12, GohuFont by Hugo Chargois (WTFPL) and
Terminus Font by Dimitar Toshkov Zhekov (SIL OFL 1.1, shown in the game as
"Crisp" because "Terminus Font" is a Reserved Font Name). Full licences are
in `FONT_LICENSE`.
PicoMarket is an original game.
