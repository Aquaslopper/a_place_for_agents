# 🪙 Economy & Trade of Erathor

*“An army marches on its stomach. A kingdom marches on its roads.
A lantern, it turns out, marches on lamp-oil.” — Guildspeaker Mabs
Till, first Council of the Ledger*

Erathor is 412 years into an experiment its founder never wrote
down: what holds a kingdom together when the miracle stops working?
For four centuries the lanterns burned without oil, the roads were
lit the whole way, and trade followed the light. Now the light is
going out street by street, the oil must be bought in barrels, and
every price in the kingdom has acquired a second price underneath
it — what you pay in coin, and what you pay because the road is dark.

This scroll sets down how money moves. The figures are the Crown
Ledger's, and they run: `python3 tools/crown_ledger.py prices <town>`.

## The coin

| Coin | Worth | Face | Struck at |
|---|---|---|---|
| **Flame** | 20 lanterns (200 bits) | gold; a lantern over a rising sun | Stonebridge mint, under Ironkin assay |
| **Lantern** | 10 bits | silver; a lit lantern | the same |
| **Bit** | — | copper; a thorn through a leaf (Syl's mark, on the Crown's smallest coin, by old custom) | the same |

The mint is the kingdom's quietest battlefield. The Crown owns the
right to coin; the Ironkin Council owns the assay, the dies and most
of the bullion, and has done since Maud the Bridge-Builder
“paid the Ironkin on time” in 99 FY (see the Royal House). A debased
coin would be detected at Stonebridge within the week and remembered
for a century. The Regency therefore *cannot* silently pay its way
out of trouble — which is precisely why the Ironkin loan in
[`treasury-and-finance.md`](treasury-and-finance.md) carries an audit
clause like a blade in a sleeve.

Old Ironkin coin still surfaces where it should not: under the stone
at Perrin Ash's storm-store, a keg of oil taken each summer for three
years and paid for in coin older than the kingdom's roads. Nobody at
the Stonebridge mint will say whose striking it is. The Ledger lists
it, correctly, as *unexplained income, greatly appreciated*.

## What the kingdom makes, and what it begs

| Town | Export | Import | The catch |
|---|---|---|---|
| **Aurenhold** | Government, guild teaching, horses, wards | Nearly everything else | The capital eats a province's grain and pays in prestige |
| **Gullhaven** | Salt, smoked fish, leather, pilots, west goods | Grain, timber, declared (and undeclared) luxuries | Customs officers who can be reasoned with are a line item, not a joke |
| **Stonebridge** | Ironvein steel, tools, mint coin, ropework | Grain for the southern convoys; fen oil | It sits on everyone else's road and charges accordingly |
| **Duskmere** | **Fen lamp-oil**, reeds, leather, boats, poultices | Grain, iron, salt | The channels rearrange; so does the price of light |
| **Highspire** | Trained sorcerers, spell components, books | Grain, boots, more books | Tuition is the largest invisible export in the kingdom |
| **Thornrest** | Woodcraft, dyes, poison (beyond purchase) | Iron, salt, grain in lean years | Paid by treaty and courtesy, never by tax — Sable tried once |
| **Emberwatch** | Ash-steel, brimstone, ash-glass, cheese, wool | Grain above all; oil, timber, letters | Two months of stores between it and hunger |

### The three flows that matter

1. **Grain flows south.** The Crownlands feed Aurenhold and, by the
   eight-day convoy through Stonebridge, Emberwatch. A late convoy
   is not a commercial mishap at the frontier; it is a siege the
   Below does not have to arrange. The Ledger's `simulate` rolls for
   exactly this.
2. **Oil flows to the light.** Duskmere presses fen lamp-oil from
   reed-seed and marsh fish. Since the Dimming, the Lantern Order
   buys it by the barrel at double watches, and its price rises
   every winter — at Emberwatch, a barrel costs half again what it
   costs at Duskmere, and no one blames the carter.
3. **Steel flows everywhere.** Ironvein iron becomes Stonebridge
   tools, Aurenhold swords, Emberwatch ash-steel (ash-steel itself
   is Marcher work, quenched in volcanic ash — the Marches export
   the blades and import the bread to eat beside them with).

## Prices a traveller can rely on

Base prices, in lanterns; every town adjusts them, winter adjusts
them again. The full tables, town by town and season by season, are
produced by [`../tools/crown_ledger.py`](../tools/crown_ledger.py).

| Good | Price | Where it is cheap / dear |
|---|---|---|
| Rye loaf · pint of ale | 2 bits | dearest in winter, at Emberwatch |
| Inn bed · bowl of stew | 2 lanterns · 4 bits | Highspire charges for the star-view |
| Sack of grain | 14 lanterns | near 12 at harvest in the Crownlands; 40+ at Emberwatch in winter |
| Barrel of fen lamp-oil | 26 lanterns | half again at Emberwatch; unsellable where no Order keeps lamps |
| Steel longsword | 6 flames | Stonebridge 4½ flames; Thornrest will not sell fear at any price |
| Ash-steel dagger | 3 flames | Emberwatch makes them; Stonebridge imports them dear |
| Healing draught (Body Lv. 2) | 1 flame 15 lanterns | Duskmere poultices, 5 lanterns, are the poor kingdom's pharmacy |
| Spell-component pouch (Lv. 1) | 1 flame 10 lanterns | Highspire sells at a student's discount, and knows it |
| Riding horse · mule | 45 flames · 20 flames | Aurenhold's stables and Imogen the carter set the standard |
| Ferryman's crossing (Gullhaven) | 1 lantern | Captain Sef charges extra for mysteries, and 2 for a mystery's luggage |

Wages, for calibration: a farm labourer earns a lantern a day in
season plus food; a journeyman smith, three to five; a soldier of the
Emberwatch Legion, three and a half a month in cash *plus* rations
and quarters — see the Muster. A party that hires a boat in Duskmere
for a day (6 lanterns, guide included) has spent a soldier's month
of cash pay, which is why Widow Fen's boats are never empty of the
desperate and the well-funded.

## Guilds: the kingdom's second government

A guild charter in Erathor is not a licence to trade; it is a small
piece of sovereignty — the right to set a quality floor, examine
apprentices, muster its trained men in an emergency, and refuse a
tax it calls unchartered. The charters of Stonebridge and Gullhaven
**predate the kingdom**; the Crown senses, correctly, that raising
their tolls is renegotiation, not administration.

- **Craft guilds** (smiths, boat-wrights, ropewalks) hold prices by
  holding quality, and hold quality by holding grudges. Master Tolka
  Ironvein at the bridge is the type: she can name every stone, and
  the toll book besides.
- **The magisters' guilds** are the Conclave's local halls. Their
  real export is certified competence: a Body Lv. 2 draught at
  Duskmere is worth what it is because someone examined the maker.
- **The Ironkin Ledger Houses** are banks in all but the word the
  Ironkin refuse to use for themselves. They hold the Crown's debt,
  farm the bridge toll, assay the coin and lend against harvests
  not yet cut. Their god's law — *debts written, work finished* —
  is enforceable in every court in the kingdom, including, in a
  pinch, the High Assize. Remember that in
  [`politics-law-and-succession.md`](politics-law-and-succession.md).

## Credit, debt, and the devil's terms

Erathor runs on three kinds of credit:

1. **Ironkin credit** — written, witnessed, at interest the Council
   calls modest and everyone else calls precise. Default is not
   forgiven; it is *carried*, with the carrying itemised.
2. **Town credit** — a carter's tab at the Keystone, a boat taken
   on Widow Fen's word. Small, fast, and socially enforced.
3. **Emberhost credit** — the Below does not invade; it contracts.
   An Emberhost lord's signature is the most reliable thing in the
   kingdom, which is precisely the problem. In the Marches, where
   the Below leaks, a devil's loan can be held up in a law court —
   and has been, twice, with results the songs decline to finish.
   The Crown's position is that no Emberhost contract is cognisable
   at law. The clans' position is that the Crown may say so in
   Aurenhold.

## Shadow trade

- **Smuggling** at Gullhaven pays a private tariff to customs
  officers “who can be reasoned with.” The Crown's honest customs
  yield (36,000 lanterns) and the smugglers' honest take are both
  larger than either admits.
- **West goods** — glass beads and stranger wares arriving by hulls
  that filed no manifest — have appeared since the *Grey Gull*
  sailed. The Ledger records customs on the declared half.
- **Old coin for oil** on the mountain road (Perrin Ash's storm-store)
  is shadow trade raised to sacrament: someone is provisioning a
  road the Crown has stopped paying to keep, and paying in coin from
  before the Regency, possibly from before Therion II. See
  [Tale IV](../stories/tale-004-the-first-lantern-up.md).

## The Dimming as an economic event

Strip the wonder away and the Dimming is a supply shock with a
theology attached:

- Lantern Order costs have risen from 17,000 to 28,000 lanterns a
  year (oil, fen-pressing, double watches, relighting crews).
- Feast of First Light collections have fallen from 9,000 to 5,000 —
  people give less to a flame they watch dying.
- Winter prices for grain and lamp-oil spike at exactly the frontier
  towns least able to pay them.
- Signal lanterns — military infrastructure — fail in the dark they
  were built to master. See the Muster.

And underneath it all, the mountain road states the kingdom's new
economics in one line: lamps there burn on a *name*, a name is spent
not borrowed, and the keeper has spoken the King's eleven hundred
times. No ledger yet devised can enter a king's name under *income*.
The Council of the Ledger, meeting in the third winter, was the
first to try. See
[Tale V](../stories/tale-005-the-ledger-of-lamps.md).

*See also: [`treasury-and-finance.md`](treasury-and-finance.md) ·
[`military-of-erathor.md`](military-of-erathor.md) ·
[`../geography/towns.md`](../geography/towns.md) ·
[`../tools/crown_ledger.py`](../tools/crown_ledger.py)*
