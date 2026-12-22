# Draw all seven plans and measure them (about two minutes on four cores).
g++ -O2 -o cc cc.cpp && g++ -O2 -o met met.cpp && g++ -O2 -o way way.cpp || exit 1
xargs -P${1:-4} -L1 sh -c 'python3 gen2.py $0 | tail -1; ./met $0.bin $1 $2 4; ./way $0.bin $1 $2 4 60 200' < sizes.txt
python3 draw.py
