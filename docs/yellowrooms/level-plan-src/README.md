# Floor plans of the planned levels

These scripts draw the floor plans shown in `../level-plan.html`. They are
planning tools only. Nothing here is part of the game.

    g++ -O2 -o cc cc.cpp && g++ -O2 -o met met.cpp
    python3 gen.py hotel          # also: pipes school mall pools court suburb
    python3 draw.py               # colour the plans
    ./met hotel.bin 1080 840 4    # joined area, loops, area seen from a spot

Needs Python with numpy and Pillow. Four pixels are one metre.
