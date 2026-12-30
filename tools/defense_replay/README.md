# GoTVR defense replay

Use a trusted local checkout, Python 3.9 or newer, and an x64 C++17 build of Clang or GCC. The script compiles a disposable test executable in a temporary subdirectory here. It never starts the game, writes to the source tree, or reads logs, saves or settings.

From this directory, pass a checkout root or its `mod/src` folder. If a compiler is missing from PATH, use `--cc` to name the binary.

```sh
python replay.py /path/to/source --cc clang++
```

The default is strict. A nonzero exit means a failed check, a missing source anchor or a compilation problem. The SHA-256 identifies the extracted fragments, fixture, included project headers and run label. To compare earlier builds that lack some paths, pass `--historical --tag baseline`. That mode lists behavior differences as diagnostics and retains the shared hard checks. Counts vary with available paths and parameter combinations. Many assertions cover adjacent milliseconds of the same boundary.

## Coverage

- Production functions and header code for enemy windups, combo phases, blade passes, proposal handling, defense receipts, queued contact decisions, follow-through and ordinary counter openings.
- The fixture feeds selected contact and delivery branches from `gotvr.cpp`. Outcome 9 is a block, 10 is an ordinary parry, and 11 is a perfect parry. A proposal may differ from the final result or never be accepted.
- Tests pair the same controller pass with a weapon and body contact. They also exercise offense already underway, fresh follow-ups, delayed offers and receipts either side of the 63 ms wait, different actors, actor recycling, repeated attack IDs, simultaneous defenses, controller and system clocks with different origins, and synthetic frame intervals from 20 to 240 Hz.
- The cases use relative timings. A key example has the motion recognized 63 ms after the first enemy query, ordinary offers at 78, 94 and 109 ms, then body contact on that pass at 125 ms. The 752 ms attack does not enter the due interval until 552 ms. The same movement must never produce a free damage hit. A separate pass or an independently recognized cut from before the query must remain eligible.
- A committed block, ordinary parry or perfect parry can arrive after an incoming query expires. The tests include a new attack from the same enemy, a second opponent, queued strikes that cross a protection boundary, and separate fresh counters. The tests also check that continuous held answers cannot suppress later offensive swings by themselves.
- Representative configuration includes 300 ms ordinary protection, 500 ms fresh-swing requirement, 40 ms perfect protection, 200 ms perfect follow-through, 245 ms intercept lead, 2.5× confirmed perfect bonus and two ordinary counters in 4 s.

## Scope

`stubs.h` supplies synthetic objects, deterministic clocks, configuration, lock checks and game callbacks. `cases.h` covers timing and identity tests. `matrix.h` covers queued decisions, result publication and actor lifetime. `lifetime.h` exercises overlapping or delayed defense outcomes, repeated queries, fresh and held controller passes, and deliveries across attack changes. It validates recognized motion against the original actor, generation, scene, pass and touch time. It also exercises actor history across repeated callbacks, changed outcomes, duplicate timestamps and wraparound. It extracts the measured motion stamp, immediate game-tick dispatch and intercept dispatch. `delivery.h` runs the saved stroke through the actual assisted and held-guard wrappers with a synthetic AI verdict. It checks that a confirmed guard with unchanged health cannot grant a parry or end a combo, and that a result for one attacker cannot invalidate a cut on a second attacker. A simulated health change verifies which recognition a successful ordinary counter charges. A stub records eligibility to prepare the optional perfect finish. The fixture uses in-process mock structures and a single simulated game thread. It checks the decision paths in isolation. It cannot verify physical blade geometry, actual controller tracking, multithreaded races, damage in a live game, GPU performance, movement, animation, audio, VFX or haptics.

If code moves, update the named extraction anchors in `replay.py` and confirm they still select each intended production branch. Keep test-only code in this directory.
