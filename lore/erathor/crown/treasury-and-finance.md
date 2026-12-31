# 💰 Treasury & Finance of Erathor — *the Crown Ledger, 412 FY*

*“The kingdom is solvent on the year and starved in the winter. If
any member of this Council finds that comforting, he may have my
strongbox key with my compliments.” — Petra Vale, Keeper of the
Crown Ledger, first Council of the Ledger*

The Treasury of Erathor is one strongbox, one mint account, one
mountain of Ironkin paper, and a Keeper who counts lamps the way
Sister Ivett counts moths — because since the Dimming, the two
counts have become the same ledger. These are its figures for the
third winter of the Dimming. They are computed, not invented: run
[`../tools/crown_ledger.py`](../tools/crown_ledger.py).

## What the Crown receives (412 FY)

| Source | Assessed | Received | Note |
|---|---:|---:|---|
| Hearth-and-land tax, Crownlands direct | 84,000 | 84,000 | paid largely in grain and kind at harvest |
| Gullhaven customs and port dues | 36,000 | 36,000 | one-twelfth on imports; officers can be reasoned with |
| Mint seigniorage and Ironvein mining royalty | 21,000 | 21,000 | struck at Stonebridge under Ironkin assay |
| Lantern Road tolls and Stonebridge bridge toll | 19,500 | 19,500 | the bridge toll is farmed by the Ironkin Council |
| Guild charters, market tolls and assize fines | 13,500 | 13,500 | old charters are hard to raise |
| Marches land tax and ash-steel royalty | 12,000 | **9,000** | 3,000 withheld — the Duke holds it against a vacant throne |
| Duskmere channel, reed-bed and boat dues | 6,500 | 6,500 | Fenlings pay gladly in coin; the channels take some back |
| Feast of First Light collections | 9,000 | **5,000** | falling since the Dimming began |
| Thornwood treaty (valued in kind) | 3,000 | 3,000 | timber rights and wardens' service, not coin |
| **Total** | **204,500** | **197,500** | 9,875 flames received |

## What the Crown spends (412 FY)

| Purpose | Lanterns | Note |
|---|---:|---|
| Road garrisons, town watches and the Lantern Watch | 46,000 | cash payroll; rations from granaries and town stores |
| Emberwatch subsidy — the wall, and the Legion's core | 41,000 | Marshal Corvath is paid in full, or the clans notice |
| Lantern Order grant — oil, lighters, double watches | 28,000 | was 17,000 before the Dimming |
| Ironkin debt service | 23,000 | Therion I and II loans; Kharr forbids default |
| Granaries, roads, bridge and lantern-post upkeep | 15,000 | an unkept lantern-post is a dark mile |
| Harbour watch and the two Crown cogs | 13,000 | chain, signal lanterns, hulls |
| Court, Council, High Assize and messengers | 11,500 | ink, horses and patience |
| Muster retainers and the Free Companies | 9,500 | paid only when actually sworn |
| Diplomacy, Thornwood gifts, far-shore inquiry | 3,500 | small gifts, large meanings |
| **Total** | **190,500** | 9,525 flames |

**Surplus on the year: 7,000 lanterns.** A healthy kingdom. A sick
one, in winter:

| Season | Received | Spent | Balance | Strongbox after |
|---|---:|---:|---:|---|
| Winter 412 | 39,500 | 53,340 | −13,840 | 10,160 (508 flames) |
| Spring 413 | 39,500 | 45,720 | −6,220 | 3,940 |
| Summer 413 | 47,400 | 45,720 | +1,680 | 5,620 |
| Autumn 413 | 71,100 | 45,720 | +25,380 | 31,000 |

*(Season shares follow the Ledger tool; the Lantern Order's bill is
the one line that grows each year the Dimming lasts.)*

## The winter problem

Taxes are paid when things are harvested. Soldiers are paid every
month. Lantern-oil burns fastest in the longest nights. So the
Crown, rich in October and poor in February, does what every
farmer in the Crownlands does: it borrows against the harvest from
the Ironkin Ledger Houses at Stonebridge, and repays at the
harvest. The loan is respectable, written, witnessed — and it is
the reason an Ironkin Ledger-Assessor sits in the Regency Council.
Credit has a seat at the table because credit has a claim on the
table: the tolls, the customs, and, if the paper is read coldly,
the bridge.

The strongbox opened winter 412 FY with **24,000 lanterns (1,200
flames)** — less than two months of the kingdom's spending — after
three years of paying for an expedition whose king did not return,
a Dimming whose relighting crews work double watches, and a
Marcher tax that arrives three-quarters written.

## The debt

- **Ironkin Ledger Houses: the Crown's working creditor.** Debt
  service runs 23,000 lanterns a year against the Therion I Storm
  Peaks loans and Therion II's expedition borrowing. The interest
  is precise; the patience is real but itemised. In the third
  winter the Houses offered a **Toll Loan**: new money against the
  Stonebridge bridge toll and Gullhaven customs, at modest
  interest, *with an audit clause* — an Ironkin assessor in the
  Treasury, counting lamps and coin alike. See
  [Tale V](../stories/tale-005-the-ledger-of-lamps.md).
- **The Duke's rival paper.** Duke Cassian does not lend to the
  Crown; he *advances* pay to Ashen clan levies in the Marches and
  calls it a gift. In the Ledger tool's forecast this recurs like a
  tolling bell — because politically it is one. A clan that takes
  the Duke's silver in February musters for the Duke in April.
- **Emberhost paper.** Not the Crown's — yet. Marcher contracts
  with the Below circulate in Emberwatch at a discount nobody in
  Aurenhold will quote aloud.
- **Debts owed *to* the Crown** are mostly grain, owed by villages
  after a bad year, and collected at a rate Petra Vale calls
  “aspirational.”

## Taxes the kingdom refuses

- **A lantern tax** (a hearth-and-lamp levy to fund relighting) was
  proposed in the third winter and refused within the hour — not on
  arithmetic but on legitimacy: taxing people for light that is
  dying taxes them for the Crown's failure. Mabs Till's guilds
  would have fought it in every market in the kingdom. The refusal
  is recorded in Tale V; the proposal will return.
- **Thornwood tax.** Tried by Sable the Quiet in 62 FY. Once.
  The treaty value carried in the Ledger (3,000, in kind) is what
  the wood permits a grateful kingdom to record.
- **Debasement.** Ruled out by assay, custom and Kharr's law
  besides. The Ironkin would know in a week.
- **Selling the bridge toll outright** to the Ironkin Council:
  offered, debated, refused — the bridge is older than the
  kingdom and the Crown's name on its toll book is older than the
  Regency's embarrassment.

## How money actually reaches a soldier, a road, a lamp

```
Harvest tax (grain) ──► granaries at Aurenhold, Stonebridge
Customs & tolls (coin) ──► strongbox ──► payroll (cash, monthly)
Ironkin bridge loans ──► strongbox (winter) ──► repaid at harvest
Feast collections ──► Lantern Order grant ──► fen oil, lighters
Fen oil (Duskmere) ──► Order stores ──► streets, roads, signals
Grain convoy (Stonebridge ──► Emberwatch, 8 days) ──► the wall
```

Every arrow on that diagram is a place where the Dimming, the
weather, the Duke, or a late convoy can put a hand. The Treasury's
whole craft, in 412 FY, is keeping all six arrows flying at once
with 1,200 flames of slack.

*See also: [`economy-and-trade.md`](economy-and-trade.md) ·
[`military-of-erathor.md`](military-of-erathor.md) ·
[`politics-law-and-succession.md`](politics-law-and-succession.md) ·
[`../stories/tale-005-the-ledger-of-lamps.md`](../stories/tale-005-the-ledger-of-lamps.md)*
