# Floor plans of the planned levels

These scripts draw the floor plans shown in `../level-plan.html`. They are
planning tools only. Nothing here is part of the game.

    sh all.sh                         # draw and measure all seven plans
    python3 gen2.py hotel             # one plan: pipes school mall pools court suburb
    ./met hotel.bin 1920 1520 4       # joined area, loops, area seen from a spot
    ./way hotel.bin 1920 1520 4 60 200  # how far one walks between spots 60 m apart

- `lib.py`, `gen.py`: the building blocks and the ways a district can be laid out.
- `tangle.py`: turned pieces, halls set in askew, slanting ways, passages that
  come out somewhere else, and doors through walls at any angle.
- `gen2.py`: the seven levels. `sizes.txt` holds their sizes in pixels.

Needs g++ and Python with numpy and Pillow. Four pixels are one metre.
