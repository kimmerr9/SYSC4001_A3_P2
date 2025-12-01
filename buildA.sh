if [ ! -d "bin" ]; then
    mkdir bin
else
    rm -f bin/*
fi

g++ part2A_101298662_101309988.cpp -o bin/part2A