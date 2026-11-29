# Kenney Racing Pack — vendored subset (CC0)

**Original pack:** [Racing Pack](https://kenney.nl/assets/racing-pack) by
**Kenney** (www.kenney.nl), CC0 1.0 Universal
(https://creativecommons.org/publicdomain/zero/1.0/). Credit is not required;
given here with thanks.

**Why vendored from a mirror:** this sandbox can only reach GitHub / npm /
PyPI, not kenney.nl. The PNGs below are byte-identical copies of the CC0
pack retrieved from GitHub mirrors that vendor the pack with attribution:

- `Datakda/top-down-racing` @ `f6ab21c65c3f8bbcbfc80665cc714b7dd95de01d`
  (`Assets/Art/Cars/`, `Assets/Art/Objects/` — README states "Kenney Racing
  Pack, CC0")
- Cross-checked against `th6lalo/top-down-racing` @
  `a3b96eb5cfa26a4660491c0b484529fe26a27734`
  (`static/cars/KENNEY-LICENSE.txt` — same CC0 text as `LICENSE.txt` here)

Only the CC0 PNGs were taken. No code from either mirror is used (the
`th6lalo` repository's own code is All-Rights-Reserved; the Kenney PNGs
inside it remain CC0 under their own terms).

## Contents

| File | Use in this game |
|---|---|
| `cars/car_black_5.png` | parked pit-lane car / highway avatar livery |
| `cars/car_blue_3.png` | parked pit-lane car / highway avatar livery |
| `cars/car_green_1.png` | parked pit-lane car / highway avatar livery |
| `cars/car_red_1.png` | parked pit-lane car / highway avatar livery |
| `cars/car_red_2.png` | parked pit-lane car / highway avatar livery |
| `cars/car_yellow_2.png` | parked pit-lane car / highway avatar livery |
| `objects/cone_straight.png` | highway near-field prop (orange cone) |
| `objects/barrier_red.png` | highway near-field prop (guardrail) |
| `objects/barrier_white.png` | highway near-field prop (guardrail) |
| `objects/tires_white.png` | highway near-field prop (tire stack) |
| `objects/barrel_red.png` | pit-lane prop |
| `objects/barrel_blue.png` | pit-lane prop |

Cars are top-down, nose-up (north). The game rotates them in code to the
facing direction; no pixels are redrawn. Runtime sprites are resized copies
(see `tools/build_kenney_cars.py`); the originals here are untouched.
