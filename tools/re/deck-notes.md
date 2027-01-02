# Decks: the one in use, and the armoury's code

From static analysis of build 131544 and `everything.ndfbin` (package `131544/NDF_Win.dat`). The code below has been read back by a
copy of the importer's steps; it has not been pasted into the game yet.

## In a battle
A team's `TTeamDeckModule` (vtable `19ADEAC`) is in bank 2 of the module tables, key `[201E6A0]+210`, slot = low half of the team's id at
`TTeam+20` (`C08839`). `+10` is a `TCurrentWargameNationDeck` (vtable `19ABDEC`, 0x34 bytes): a hash map at `+8` (count in the low 27
bits), entries at `+C`, 0x44 bytes each and one after the other: `+0` the unit's descriptor, `+C`/`+10` what is left for each
experience level (`BC1650`), then maps for transports. The descriptor's `+A8` is `Factory`: 3 supply, 6 infantry, 7 planes, 8 vehicles,
9 tanks, 10 recon, 11 helicopters, 12 ships, 13 support (names in the enumeration at `1982A8B`).

## The code
`TShowRoomDeckSerializer` (instance at `[203CD60]`), importer `C09A50`, called by the import window (`1238790`). `@`, then base64; bits from
the highest down (`C0E190`). Widths from the table `19AE950` (second row, for codes with `@`):

| Bits | What |
| --- | --- |
| 2 | side: 0 NATO, 1 PACT |
| 5 | country, a place in `CountriesNATO` or `CountriesPACT`; past the end: none |
| 5 | coalition, in `Coalitions`; past the end: none |
| 3 | specialisation, in `UnitTypes`; past the end: none |
| 2 | era, in `Categories`; past the end: any |
| 4, 5 | how many cards with two transports, and with one |
| 3, 11, 11, 11 | each of the first: experience, unit, transport, landing craft |
| 3, 11, 11 | each of the second: experience, unit, transport |
| 3, 11 | all others, until fewer than 14 bits are left |

Units are numbers from `OtanUnitIds` or `PactUnitIds`. Rules: `TShowRoomDeckRuleManager` (`DefaultCostMatrix`: what the n-th card of a category costs;
5 slots each; 45 points, plus the country's `ActivationPoints`, 15 for the US).

## The example deck (`DV_DECK_CODE`, dev_state.h)
US, no specialisation, 17 cards, 26 of 60 points: MRC108, HEMTT, FOB; Riflemen and LAAD Redeye in M113A2; M1IP, M1; OH-58C, Humvee GAU; M109A2, M106A2, M163
PIVADS; M901 TOW; AH-1W, AH-1F; F-111F, F-15C. Both infantry cards with their transport are as in Eugen's own US deck.
