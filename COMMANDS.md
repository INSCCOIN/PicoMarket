# PicoMarket commands

Press **`:`** (or **`/`** for admin commands) in a game to open the command line, type a command,
then press **Enter**. Up/Down on the command line recalls your last 16
commands. Tickers are not case-sensitive (`nova` = `NOVA`).

In the examples, `NOVA` stands for any ticker.

---

## Keys

| Key | What it does |
|---|---|
| `Space` | Pause / resume the clock |
| `+` / `-` | Speed: x0.25 up to x100 (15 steps) |
| `.` / `F2` / `F3` | Step 1 hour / 1 day / 1 week |
| `1`..`7`, `0` | Hubs: 1 Market (List, Heatmap), 2 Asset (Quote, Chart), 3 Me (Portfolio, Orders, Review), 4 World (News, Economy, Brokers), 5 Desk (Futures & FX, Log), 6 Options (on the open stock), 7 Bank, 0 Saves. Press the number again for the hub's next page |
| `Esc` | Back to the market |
| `:` | Command line. `Tab` completes the command or ticker; the line above shows its usage |
| `/` | Command line, started with `/` for an admin command |
| `M` | Main menu |
| `F1` | Help for this screen; `Esc` there lists every topic |
| `F4` | Futures & currencies |
| `F5` | Quick save |
| `F6` | Scenario goal |
| `F7` | Heatmap |
| `F8` | Full-screen chart |
| `F9` | Option chain |
| `F10` | Admin menu: `←`/`→` group, `↑`/`↓` or a letter picks a command, `Enter` fills in and runs it |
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

There are eight banks, made up for each new game. Each is tied to a listed
asset: a Finance stock (the bank *is* that company) or an ETF (a private bank
whose health follows that fund). Each sets its own deposit and loan rates.
`BANK` is `1`, `2` or `3` (also `@2`, `#2`, `b2`); without it the bank
selected on the Bank screen is used. Amounts take `5000`, `5k`, `1.5m`, `$2,000`.

| Command | What it does |
|---|---|
| `bank [BANK]` | Open the Bank (hub `7`) |
| `deposit AMT\|all [BANK]` (`dep`) | Put cash in a bank. No term: it stays there, earning the bank's rate, until you withdraw it |
| `withdraw AMT\|all [BANK]` (`wd`) | Take a deposit back out, no fee |
| `borrow AMT\|max [@BANK]` | Borrow on that bank's credit line (floating rate) |
| `borrow AMT TERM [monthly\|yearly] [@BANK]` | A fixed-rate term loan of 1 to 360 months (`18m`, `10y`). `monthly`/`yearly` pays it off in instalments from cash; otherwise it is due at the end. Up to 4 |
| `repay AMT\|all [@BANK]` | Pay debt down: credit lines first, then term loans ending soonest |

No keyboard? **F12 (Actions)** has every command below as a menu with values
you pick with `<` `>`; it runs the same command.

Amounts can be short: `deposit 1b`, `withdraw 250k`, `borrow 2.5m 10y monthly`,
`repay 1t`. The suffixes are the ones the screens show: `k`, `m`, `b`, `t`,
`qa`, `qi`, `sx` (any case); `$` and commas are ignored (`$1,500`).
Buy and sell quantities take them too: `buy ACME 2.5k`, `sell BTC 1k`, and
in the trade ticket type `2.5k` in the quantity box.
| `help CMD` | How to use one command, e.g. `help borrow` |

On the Bank screen (`7`): `←`/`→` choose a bank, `D` deposit, `W` withdraw,
`L` borrow, `R` repay. Rates start from the policy rate (term loans from the
yield curve), plus the bank's own offset and your credit-grade spread (AAA 1%
… CCC 10%). A bank whose asset falls hard is STRESSED and pays and charges
more; past -45% over 60 days, or if its company is in distress, it stops
lending. If its stock is delisted the bank **fails**: deposits are paid back up
to $250,000 plus half of the rest, debts stay owed, and a new bank takes its
place. Spread money across banks to be safe. Your credit limit is your equity
times 100% (AAA) down to 0% (CCC), reviewed every 21 trading days; missed
instalments cost a grade. If equity falls below a third of your debt, the
banks make a loan margin call.

---|---|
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
| | `speed max` | Fastest (x100) |
| | `speed` | Show the current speed |
| `step` | `step 6h` / `step 2d` / `step 1w` | Jump ahead while paused (a day is 7 hours, a week 5 days) |
| `save` | `save 2` | Save to slot 2 (1-8); `save` alone uses the quick-save slot |
| `load` | `load 2` | Load slot 2 |
| `new` | `new` / `new 123456` | New game, with an optional world seed |
| `admin` | `/help` | Admin and sandbox commands (below) |

---

## Admin commands

Press `F10` for the admin menu: pick a group and a command, fill in its
values and press `Enter`. Or press `/` and type the command, e.g. `/crash 20`.
`/help` opens the admin menu too.

> Every admin command is logged in the News, and the game is marked as
> using them. A scenario or challenge played with admin commands is
> **unranked**.

### Market and time

| Command | What it does |
|---|---|
| `/crash [PCT]` | Market-wide crash |
| `/boom [PCT]` | Market-wide boom |
| `/news TK\|sector\|market\|crypto PCT` | Fake news moving a ticker, a sector, the market or crypto |
| `/pump TK PCT` | Push a price up |
| `/dump TK PCT` | Push a price down |
| `/price TK P` | Set a price |
| `/vol TK PCT` | Set an asset's volatility (1-300% a year) |
| `/halt TK [HRS]` | Halt trading |
| `/unhalt TK` | Resume trading |
| `/phase expansion\|peak\|contraction\|trough\|recovery` | Set the economic phase |
| `/rate PCT` | Set the central-bank rate |
| `/freeze` | Freeze / unfreeze prices |
| `/skip DAYS` | Skip ahead |
| `/day N` | Jump forward to day N (time only goes forward) |

### Companies

| Command | What it does |
|---|---|
| `/ipo` | A new company lists now |
| `/takeover TK [PCT]` | Cash takeover at a premium |
| `/split TK 3` / `/split TK 1:10` | Stock split / reverse split |
| `/crisis TK` | Start a debt crisis |
| `/dividend TK AMT` | Declare a dividend |
| `/earnings TK` | Report earnings now |
| `/bankrupt TK` | Bankrupt the company |
| `/rename TK NEW [Name]` | New ticker and, optionally, a new name |

### You and the brokers

| Command | What it does |
|---|---|
| `/cash N` | Add cash (negative takes cash away) |
| `/give TK QTY` | Add a position (negative = short) |
| `/clear` | Close all positions at market |
| `/undo` | Undo your last trade |
| `/resetstats` | Count returns from now |
| `/broker add [strategy]` | Add an AI fund |
| `/broker NAME cash N` | Set a fund's cash |
| `/broker NAME remove` | Remove a fund |

`NAME` is the first word of the fund's name.

### The bank

`BANK` is 1 to 8; when left out, bank 1.

| Command | What it does |
|---|---|
| `/banks` or `/bank new` | Make eight new banks (balances move with them) |
| `/bank BANK rate dep\|loan PCT` | Fix a bank's deposit or loan rate; `market` instead of PCT undoes it |
| `/bank BANK tie TK` | Tie the bank to another Finance stock or ETF |
| `/bank BANK fail` | The bank fails now |
| `/loan AMT [BANK]` | Set your credit line at that bank (cash changes to match) |
| `/deposit AMT [BANK]` | Add a deposit without spending cash |
| `/tloan AMT TERM [monthly\|yearly] [BANK]` | Add a term loan, ignoring the limit and grade |
| `/credit GRADE` | Set your credit grade (AAA AA A BBB BB B CCC) |
| `/forgive [all\|lines\|N]` | Write debt off: everything, the credit lines, or the Nth term loan |
| `/freeloans` | Loans charge no interest (on/off) |
| `/loancall` | Make a loan margin call now |
| `/bankreset` | Remove all deposits and loans, grade back to A (cash kept) |

### Utility

| Command | What it does |
|---|---|
| `/fair [TK]` | Fair value against the price |
| `/reveal` | Show fair values on charts |
| `/nomargin` | Margin calls on / off |
| `/freetrade` | Fees on / off |
| `/log` | How many admin commands were used |

### Rates and bonds

| Command | What it does |
|---|---|
| `/yield 2y\|10y\|hy PCT` | Set a yield (`hy` = high-yield spread over government) |
| `/invert [PCT]` | 10Y below 2Y by PCT (default 0.5) |

### Crypto events

| Command | What it does |
|---|---|
| `/depeg [PCT]` | Stablecoin off its peg (default -20, `0` fixes it) |
| `/unlock COIN [PCT]` | Token unlock now |
| `/halving COIN` | Cut new supply |
| `/burn COIN [PCT]` | Burn supply |
| `/hype COIN -1..1` | Set the coin's own hype |

Bonds and index funds can't split, report earnings or go bankrupt.
