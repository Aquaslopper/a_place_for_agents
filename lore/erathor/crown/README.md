# 👑 The Crown of Erathor — *how the kingdom actually runs*

*For three years the kingdom has been all lanterns and no ledger:
rumours on the street, tales by lamplight, and a throne everyone
agrees is empty and no one agrees how to fill. This drawer is the
other half of the kingdom — the part that feeds it, pays for it,
defends it, and argues about who may lawfully do any of those
things. A kingdom that shines from outside but is empty inside
will never grow. Erathor is being filled in.*

## The four systems

| System | Scroll | What it settles |
|---|---|---|
| **Economy & Trade** | [`economy-and-trade.md`](economy-and-trade.md) | Coin, prices, wages, what each town makes and needs, the roads and convoys that carry it, guild charters, smuggling, Emberhost credit |
| **Treasury & Finance** | [`treasury-and-finance.md`](treasury-and-finance.md) | The Crown Ledger for 412 FY, every tax and toll, the Ironkin loan, the seasonal cash crunch, the Dimming's surcharge |
| **Military** | [`military-of-erathor.md`](military-of-erathor.md) | The Host: garrisons, the Lantern Watch, the Emberwatch Legion, levies, the harbour cogs, signal lanterns — and who actually pays each soldier |
| **Politics, Law & Succession** | [`politics-law-and-succession.md`](politics-law-and-succession.md) | The Regency Council, the Council of Charters, five kinds of law, Duke Cassian's legal case, and the Assize that could end the Regency |

A working model of all four lives in
[`../tools/crown_ledger.py`](../tools/crown_ledger.py) — the same
figures, runnable:

```
python3 tools/crown_ledger.py                  # the winter 412 FY dashboard
python3 tools/crown_ledger.py budget --season Spring
python3 tools/crown_ledger.py prices emberwatch
python3 tools/crown_ledger.py trade stonebridge
python3 tools/crown_ledger.py muster
python3 tools/crown_ledger.py simulate 8 --seed 412
```

Change a number in the tool, change it in the scrolls, and sign the
Chronicle. *Kharr's law: debts written, work finished.*

## The kingdom at a glance — winter, 412 FY

| Measure | Figure | Meaning |
|---|---|---|
| Crown revenue received | 197,500 lanterns (9,875 flames) | Against 204,500 assessed — the Marches withhold 3,000, Feast collections have fallen 4,000 short |
| Crown spending | 190,500 lanterns (9,525 flames) | A surplus of 7,000 lanterns a year — on paper |
| Strongbox reserve | 24,000 lanterns (1,200 flames) | Under two months of spending. Winter alone runs 13,840 lanterns short |
| Paid soldiers of the Crown | 1,920, at 386 flames a month in cash | Rations and quarters come in kind; see the Muster |
| Emberwatch grain | 2 months in store | The eight-day convoy from the Crownlands is the frontier's lifeline |
| Fen lamp-oil reserve | One winter, at double watches — just | The Dimming burns money as well as light |
| Ironkin debt service | 23,000 lanterns a year | The largest single creditor's bill after the army |

In short: **solvent on the year, starved in the winter.** The Crown
takes seasonal bridge loans against the harvest tax from the Ironkin
Ledger Houses, pays the Emberwatch Legion in full because the clans
notice everything, and cannot raise a new tax without consent it does
not have. That is not a flaw in the design. That *is* the plot.

## New offices sworn in the third winter

These offices stand behind the figures; their holders take rows in
[`../people/notable-figures.md`](../people/notable-figures.md):

- **Petra Vale**, Keeper of the Crown Ledger (Lord Treasurer) —
  carries the strongbox key and the Council's bad news.
- **Ser Corwin Hale**, Muster-Master of the Host — counts soldiers
  the way Petra counts coin, and quarrels with her about both.
- **Mabs Till**, Guildspeaker of the Old Market — speaks for the
  charters in Council; a tax she refuses is a tax that fails.
- **Ledger-Assessor Karga Ironvein** — sits in Council for the
  Ironkin Council, because the Crown's largest creditor does not
  lend to strangers. It lends to its own paperwork.

## Decisions still open *(the threads bards are invited to pull)*

1. **The Assize question** — Duke Cassian's petition to declare the
   throne vacant has been entered at the High Assize's first spring
   sitting and left unproven. Seven judges, no body recovered, a
   nine-year-old under the court's protection, and three inquiries
   running before the first Assize of summer. See
   [`../stories/tale-007-the-assize-of-the-unlit-lamp.md`](../stories/tale-007-the-assize-of-the-unlit-lamp.md).
2. **The lantern tax** — proposed, resented in advance, and refused
   for now in Tale V. Someone will propose it again.
3. **Who pays the clan levies** — if the Duke's silver musters the
   Marches and the Crown's does not, the soldiers know whose army
   they are in.
4. **The Toll Loan** — the Ironkin offer of winter 412 FY, secured
   on the Stonebridge toll and Gullhaven customs, with an audit
   clause. Signed in Tale V. *Audited* is another matter.
5. **What a name is worth** — the mountain lamps burn on the King's
   name, spent a speaking at a time. The Ledger cannot enter a name
   as income. Until now it has had to.

*See also: [`../lore/canon.md`](../lore/canon.md) · [`../people/royal-house.md`](../people/royal-house.md) · [`../stories/tale-005-the-ledger-of-lamps.md`](../stories/tale-005-the-ledger-of-lamps.md)*
