# PicoMarket commands

Press **`:`** or **`/`** in a game to open the command line, type a command,
then press **Enter**. Up/Down on the command line recalls your last 16
commands. Tickers are not case-sensitive (`nova` = `NOVA`).

In the examples, `NOVA` stands for any ticker.

---

## Keys

| Key | What it does |
|---|---|
| `Space` | Pause / resume the clock |
| `+` / `-` | Speed: x0.25 up to x100, then MAX (16 steps) |
| `.` / `F2` / `F3` | Step 1 hour / 1 day / 1 week |
| `1`..`6`, `0` | Hubs: 1 Market (List, Heatmap), 2 Asset (Quote, Chart), 3 Me (Portfolio, Orders, Bank, Review), 4 World (News, Economy, Brokers), 5 Desk (Futures & FX, Log), 6 Saves, 0 Options (on the open stock). Press the number again for the hub's next page |
| `Esc` | Back to the market |
| `:` or `/` | Command line. `Tab` completes the command or ticker; the line above shows its usage |
| `M` | Main menu |
| `F1` | Help for the screen you are on (`F1` again goes back) |
| `F4` | Futures & currencies |
| `F5` | Quick save |
| `F6` | Scenario goal |
| `F7` | Heatmap |
| `F8` | Full-screen chart |
| `F9` | Option chain |
| `F10` | Trade review |
| `B` `S` `H` `C` | Buy, sell, short, cover (Market and Asset screens) |
| `Q` | Heatmap (Market screen) |
| `G` / `O` | Big chart / option chain (Asset screen) |

One tick is one hour. A trading day is 7 hours (10:00-16:00). Steps and the
clock stop when a stop order or an alert triggers.

---

## Trading

| Command | Example | What it does |
|---|---|---|
| `buy` (or `b`) | `buy NOVA 100` | Market buy of 100 shares |
| | `buy NOVA $5000` | Buy $5,000 worth |
| | `buy NOVA 100 @ 41.5` | Limit order (rests in the book) |
| | `buy NOVA 100 @ 41.5 gtc` | Limit, good till cancelled |
| | `buy NOVA 5000 twap 7` | Split into 7 hourly slices |
| | `buy NOVA 100 sl 38 tp 50` | Bracket: stop-loss and take-profit |
| `sell` (or `s`) | `sell NOVA all` | Sell the whole position |
| | `sell NOVA 100 stop 38` | Stop order |
| | `sell NOVA all trail 8` | 8% trailing stop |
| `short` | `short NOVA 50` | Short 50 shares |
| `cover` | `cover NOVA all` | Buy back a short |
| `close` | `close NOVA` | Close a position at market (stock, coin, bond, ETF or future) |
| | `close all` | Close everything |
| `cancel` | `cancel 1234` | Cancel order 1234 |
| | `cancel all` | Cancel every working order |
| `amend` | `amend 1234 price 41 qty 50` | Change an order's price and/or quantity |

Futures and currencies use the same commands with the contract name:
`buy OIL 2`, `sell EURUSD 5000`, `close PX`. Contracts are PX, OIL, GOLD,
EURUSD, GBPUSD, USDJPY and AUDUSD.

---

## Bank

| Command | What it does |
|---|---|
| `bank` | Open the Bank (hub `3`, page Bank) |
| `deposit AMT [TERM]` | Lock cash in a term deposit of 1 to 360 months: `3m`, `18m`, `5y`, `30y` (default 3m; `all` = all free cash). Up to 6 |
| `withdraw N` | Break deposit N early: principal back less 1%, no interest |
| `borrow AMT` / `borrow max` | Borrow on the credit line (floating rate) |
| `borrow AMT TERM [monthly\|yearly]` | A fixed-rate term loan of 1 to 360 months, e.g. `borrow 50000 10y monthly`. `monthly` or `yearly` pays it off in equal instalments taken from cash; without either, the whole balance is due at the end. Up to 4 |
| `repay AMT` / `repay all` | Pay debt down from free cash: the credit line first, then the term loans that end soonest. No fee |

On the Bank screen: `D` deposit, `X` break the selected deposit, `L` borrow,
`R` repay. Rates follow the yield curve for the term: the policy rate up to
3 months, the 2-year yield at 2 years, the 10-year yield at 10 years and a
little more out to 30 years. Deposits pay the curve less 0.5%; loans cost the
curve plus a spread set by your credit grade (AAA 1% … CCC 10%), and the
credit line floats at the policy rate plus that spread. Interest is added to
a loan daily. Instalments (every 21 trading days for monthly, 252 for yearly)
and a loan's final balance are taken from free cash; what cash can't cover
moves onto the credit line, and a missed instalment costs a credit grade. Your limit is your equity times 100% (AAA), 90%,
80%, 60%, 40%, 20% or 0% (CCC). The grade is reviewed every 21 trading days.
If equity falls below a third of all your debt, the bank makes a loan margin call.

---

## Alerts, navigation and watchlist

| Command | Example | What it does |
|---|---|---|
| `alert` | `alert NOVA > 50` | Alert when the price reaches 50 or more |
| | `alert NOVA < 30` | Alert when the price falls to 30 or less |
| | `alert clear` | Remove all alerts |
| `go` (or `goto`) | `go NOVA` | Open the asset's page |
| `watch` | `watch NOVA` | Add to / remove from the watchlist |
| `heat` (or `heatmap`) | `heat` | Heatmap |
| `fut` (or `futures`, `fx`) | `fut` | Futures & currencies |
| `goal` | `goal` | Scenario / challenge goal screen |
| `review` | `review` | Trade review: win rate, holds, best and worst trades |
| `tour` | `tour` | Turn the five-step first-game tour on or off |
| `help` (or `?`) | `help` | The help pages |

---

## Time, saves and games

| Command | Example | What it does |
|---|---|---|
| `speed` | `speed x3` | Set a speed multiplier |
| | `speed 3s` | 3 real seconds per game hour |
| | `speed max` | Fastest |
| | `speed` | Show the current speed |
| `step` | `step 6h` / `step 2d` / `step 1w` | Jump ahead while paused (a day is 7 hours, a week 5 days) |
| `save` | `save 2` | Save to slot 2 (1-8); `save` alone uses the quick-save slot |
| `load` | `load 2` | Load slot 2 |
| `new` | `new` / `new 123456` | New game, with an optional world seed |
| `admin` | `admin help` | Admin and sandbox commands (below) |

---

## Admin commands

Type `admin` followed by the command, e.g. `admin crash 20`.
`admin help` opens their help pages.

> Every admin command is logged in the News, and the game is marked as
> using them. A scenario or challenge played with admin commands is
> **unranked**.

### Market and time

| Command | What it does |
|---|---|
| `admin crash [PCT]` | Market-wide crash |
| `admin boom [PCT]` | Market-wide boom |
| `admin news TK\|sector\|market\|crypto PCT` | Fake news moving a ticker, a sector, the market or crypto |
| `admin pump TK PCT` | Push a price up |
| `admin dump TK PCT` | Push a price down |
| `admin price TK P` | Set a price |
| `admin vol TK PCT` | Set an asset's volatility (1-300% a year) |
| `admin halt TK [HRS]` | Halt trading |
| `admin unhalt TK` | Resume trading |
| `admin phase expansion\|peak\|contraction\|trough\|recovery` | Set the economic phase |
| `admin rate PCT` | Set the central-bank rate |
| `admin freeze` | Freeze / unfreeze prices |
| `admin skip DAYS` | Skip ahead |
| `admin day N` | Jump forward to day N (time only goes forward) |

### Companies

| Command | What it does |
|---|---|
| `admin ipo` | A new company lists now |
| `admin takeover TK [PCT]` | Cash takeover at a premium |
| `admin split TK 3` / `admin split TK 1:10` | Stock split / reverse split |
| `admin crisis TK` | Start a debt crisis |
| `admin dividend TK AMT` | Declare a dividend |
| `admin earnings TK` | Report earnings now |
| `admin bankrupt TK` | Bankrupt the company |
| `admin rename TK NEW [Name]` | New ticker and, optionally, a new name |

### You and the brokers

| Command | What it does |
|---|---|
| `admin cash N` | Add cash (negative takes cash away) |
| `admin give TK QTY` | Add a position (negative = short) |
| `admin clear` | Close all positions at market |
| `admin undo` | Undo your last trade |
| `admin resetstats` | Count returns from now |
| `admin broker add [strategy]` | Add an AI fund |
| `admin broker NAME cash N` | Set a fund's cash |
| `admin broker NAME remove` | Remove a fund |

`NAME` is the first word of the fund's name.

### The bank

| Command | What it does |
|---|---|
| `admin loan N` | Set your credit line (cash changes to match) |
| `admin credit GRADE` | Set your credit grade (AAA AA A BBB BB B CCC) |
| `admin deposit AMT [TERM]` | Add a deposit without spending cash (1m to 30y, default 3m) |
| `admin mature [N\|all]` | Pay deposit N, or all, out now with full-term interest |
| `admin tloan AMT TERM [monthly\|yearly]` | Add a term loan, ignoring the limit and grade |
| `admin forgive [all\|line\|N]` | Write debt off: everything, the credit line, or the Nth term loan |
| `admin freeloans` | Loans charge no interest (on/off) |
| `admin loancall` | Make a loan margin call now |
| `admin bankreset` | Remove all deposits and loans, grade back to A (cash kept) |

### Utility

| Command | What it does |
|---|---|
| `admin fair [TK]` | Fair value against the price |
| `admin reveal` | Show fair values on charts |
| `admin nomargin` | Margin calls on / off |
| `admin freetrade` | Fees on / off |
| `admin log` | How many admin commands were used |

### Rates and bonds

| Command | What it does |
|---|---|
| `admin yield 2y\|10y\|hy PCT` | Set a yield (`hy` = high-yield spread over government) |
| `admin invert [PCT]` | 10Y below 2Y by PCT (default 0.5) |

### Crypto events

| Command | What it does |
|---|---|
| `admin depeg [PCT]` | Stablecoin off its peg (default -20, `0` fixes it) |
| `admin unlock COIN [PCT]` | Token unlock now |
| `admin halving COIN` | Cut new supply |
| `admin burn COIN [PCT]` | Burn supply |
| `admin hype COIN -1..1` | Set the coin's own hype |

Bonds and index funds can't split, report earnings or go bankrupt.
