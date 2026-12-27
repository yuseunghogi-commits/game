# Credits and licence

## The licence of this game

Content relating to the Backrooms is licensed under
[Creative Commons Attribution-ShareAlike 3.0](https://creativecommons.org/licenses/by-sa/3.0/) and all concepts originate from
<http://backrooms-wiki.wikidot.com/> and its authors. Yellow Rooms (this folder, `unreal/YellowRooms59`), being derived from this
content, is hereby also released under Creative Commons Attribution-ShareAlike 3.0. The full text is in [LICENSE](LICENSE).

In short: anybody may copy, change, share and sell it, as long as they name the sources below, say what they changed, and pass it
on under the same licence. Unreal Engine itself is not covered: it belongs to Epic Games and has its own terms.

## The creatures

| In the game | Based on | By |
|---|---|---|
| Smilers (Level 2) | ["Entity 3"](https://backrooms-wiki.wikidot.com/entity-3), Backrooms Wiki | Palico22; rewritten by Stretchsterz |
| Hounds (Level 1) | ["Entity 8"](https://backrooms-wiki.wikidot.com/entity-8), Backrooms Wiki | Palico 22; rewritten by 1000dumplings |
| Facelings (Levels 4 to 6) | ["Entity 9"](https://backrooms-wiki.wikidot.com/entity-9), Backrooms Wiki | Jo and Higher Being Love Cereal!, with explorers of the Backrooms Reddit; first rewrite 1000dumplings, present rewrite Nikuchan |
| Skin-Stealers (Levels 1 and 3) | ["Entity 10"](https://backrooms-wiki.wikidot.com/entity-10), Backrooms Wiki | AndromedaMapping1; rewritten by 1000dumplings |
| Deathmoths (Level 1) | ["Entity 4"](https://backrooms-wiki.wikidot.com/entity-4), Backrooms Wiki | DrAkimoto |
| Clumps (Levels 2 and 3) | ["Entity 5"](https://backrooms-wiki.wikidot.com/entity-5), Backrooms Wiki | Kekcroc; rewritten by TrailmixNCocoa |
| Dullers (Levels 3, 4 and 13) | ["Entity 6"](https://backrooms-wiki.wikidot.com/entity-6), Backrooms Wiki | an anonymous user of the Fandom wiki or Reddit; rewritten by Stretchsterz |
| Wretches (Levels 2 and 6) | ["Entity 15"](https://backrooms-wiki.wikidot.com/entity-15), Backrooms Wiki | Stretchsterz and etoisle |
| Partygoers (Levels 5 and 13) | ["Entity 67"](https://backrooms-wiki.wikidot.com/entity-67), Backrooms Wiki | Robert Goerman and MC_Crafter_24_7 |
| Drowners (Level 7) | ["Entity 232"](https://backrooms-wiki.wikidot.com/entity-232), Backrooms Wiki | Derrick770 |

All ten pages are under CC BY-SA 3.0 and were read in December 2026.

**What was taken:** the names, the idea of each creature, how it looks as the page describes it, and how it behaves.
**What was changed:** nobody dies and there is no blood (one who is caught wakes up somewhere they have been before); which levels
they live in, how fast they are and how long they keep at it were set for this game; much that the pages tell is left out.
**What was not used:** the pages' text, photographs and drawings. Bodies and skin were made for this game by the code in this folder, their movement and
their voices as told below. Some of the pages show pictures under other licences: none of them was used, nor were bodies modelled after them.

## How they are built

**MakeHuman base mesh and targets**, from *MPFB2* by the MakeHuman community: the shape under the people and most creatures (heads,
hands, bodies). Released under CC0 1.0, so no credit is required; it is given gladly. `Tools/Figures/make_figures.py` turns that data
into `YRFigureData.inl`: poses it as our skeleton stands, smooths what nobody needs to see, and makes the figure without a face.
None of MakeHuman's or MPFB2's program code is used.

## How they move

Everybody who goes on two feet moves after recordings of real people:

**100STYLE**, by Ian Mason, Sebastian Starke and Taku Komura (*Real-Time Style Modelling of Human Locomotion via Feature-Wise
Transformations and Local Motion Phases*, 2022, [doi 10.1145/3522618](https://doi.org/10.1145/3522618)), data at
[doi 10.5281/zenodo.8127870](https://doi.org/10.5281/zenodo.8127870), licensed under
[Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/).

**What was changed:** eleven minutes in 162 stretches were cut out of 40 of the recordings, thinned out to thirty moments a second, put on a
smaller skeleton and stored as whole numbers (`YRMotionData.inl`); the lean of somebody who runs in circles was taken out. Which moment
follows which, feet that are held still while they stand, lean, looking about and reaching are this game's.
`Tools/Recordings/recordings.py` does the cutting. The recordings' authors have nothing to do with this game and do not endorse it.

## What is heard

Voices, steps, doors, water, wind and the air of the rooms are made of recordings from [OpenGameArt](https://opengameart.org/), all
released under CC0 1.0 (one, "Footsteps Leather, Cloth, Armor", under CC0 or OGA-BY 3.0: taken as CC0). No credit is required; it is
given gladly:

| Recording | By |
|---|---|
| [25 CC0 mud sfx](https://opengameart.org/content/25-cc0-mud-sfx) | rubberduck |
| [4 Door Closes](https://opengameart.org/content/4-door-closes) | StarNinjas |
| [40 CC0 water / splash / slime SFX](https://opengameart.org/content/40-cc0-water-splash-slime-sfx) | rubberduck |
| [7 mechanical clicks and buzzes](https://opengameart.org/content/7-mechanical-clicks-and-buzzes) | qubodup |
| [Airvent Loop](https://opengameart.org/content/airvent-loop) | Longor |
| [AMB Outside 1](https://opengameart.org/content/amb-outside-1) | Kresiek The Furry |
| [Bicycle Horn](https://opengameart.org/content/bicycle-horn) | AntumDeluge |
| [Breathing Tired](https://opengameart.org/content/breathing-tired) | mikeask |
| [Children voices](https://opengameart.org/content/children-voices) | Yaroslav_Novikov |
| [Creaky Door Hinge Spooky](https://opengameart.org/content/creaky-door-hinge-spooky) | the author of that page |
| [Crickets Ambient Noise - loopable](https://opengameart.org/content/crickets-ambient-noise-loopable) | Wolfgang_ |
| [Crowd Shouting/Speaking Ambience](https://opengameart.org/content/crowd-shoutingspeaking-ambience) | StarNinjas |
| [Dialog vocal samples](https://opengameart.org/content/dialog-vocal-samples) | MirceaKitsune |
| [Dog Snarl Grunt Grumble](https://opengameart.org/content/dog-snarl-grunt-grumble) | qubodup |
| [Dog sounds](https://opengameart.org/content/dog-sounds) | pauliuw |
| [Door Lock Sounds](https://opengameart.org/content/door-lock-sounds) | Cough-E |
| [Door Open, Door Close Set](https://opengameart.org/content/door-open-door-close-set) | qubodup |
| [Droning Sound Effects](https://opengameart.org/content/droning-sound-effects) | bretbernhoft |
| [Electric Buzz](https://opengameart.org/content/electric-buzz) | themightyglider |
| [Fantozzi's Footsteps (Grass/Sand & Stone)](https://opengameart.org/content/fantozzis-footsteps-grasssand-stone) | qubodup |
| [Female Scream 1](https://opengameart.org/content/female-scream-1) | Nocturnal_Vanguard |
| [Footsteps Leather, Cloth, Armor](https://opengameart.org/content/footsteps-leather-cloth-armor) | HaelDB |
| [General Household Sound Effects](https://opengameart.org/content/general-household-sound-effects) | bretbernhoft |
| [Ghost breath](https://opengameart.org/content/ghost-breath) | qubodup |
| [Hungry ghoul](https://opengameart.org/content/hungry-ghoul) | Darsycho |
| [Insect Sounds](https://opengameart.org/content/insect-sounds) | fvcalderan |
| [Iron Door](https://opengameart.org/content/iron-door) | themightyglider |
| [Large Wings Flap](https://opengameart.org/content/large-wings-flap) | AntumDeluge |
| [Mechanical Sounds](https://opengameart.org/content/mechanical-sounds) | BMacZero |
| [Metal footsteps on concrete](https://opengameart.org/content/metal-footsteps-on-concrete) | Thimras |
| [Metal Impact Sounds](https://opengameart.org/content/metal-impact-sounds) | BMacZero |
| [Monster snarls](https://opengameart.org/content/monster-snarls) | Darsycho |
| [Muffled Distant Explosion](https://opengameart.org/content/muffled-distant-explosion) | NenadSimic |
| [Object Dropping into Water](https://opengameart.org/content/object-dropping-into-water-0) | angeloyazar |
| [old elevator door](https://opengameart.org/content/old-elevator-door) | sinny |
| [Scrapes](https://opengameart.org/content/scrapes) | AntumDeluge |
| [SFX - Circuit breaker](https://opengameart.org/content/sfx-circuit-breaker) | CleytonKauffman |
| [Steam boiler sound loop](https://opengameart.org/content/steam-boiler-sound-loop) | bart |
| [Steps in wood floor](https://opengameart.org/content/steps-in-wood-floor) | mikeask |
| [Stone Door](https://opengameart.org/content/stone-door) | bonebrah |
| [Tree Creaking](https://opengameart.org/content/tree-creaking) | AntumDeluge |
| [Undead Moans](https://opengameart.org/content/undead-moans) | AntumDeluge |
| [Water Waves](https://opengameart.org/content/water-waves) | qubodup |
| [windy ambient noise](https://opengameart.org/content/windy-ambient-noise) | Some Weirdo |

**What was changed:** stretches were cut out, played slower or faster, filtered, laid over one another and given a room
(`Tools/Sounds/make_sounds.py`; `sources.txt` beside it lists the pages). The buzz of the fluorescent lamps is no recording: it is
worked out from how a lamp's choke is pulled by the mains.

## Everything else

The levels are this game's own places. The general idea of the Backrooms, and Level 0's yellow rooms, are the wiki's and its
authors' (see above). Pictures, surfaces and music are generated by `Source/YellowRooms/Art`,
and so are the sounds that are not in the list above.
