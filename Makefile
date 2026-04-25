default: test1 benchmark

test1: test1.cpp SmallSet.h
	g++ -O3 -Wall -g -o$@ $<

benchmark: benchmark.cpp SmallSet.h
	g++ -O3 -Wall -g -o$@ $<

clean:
	rm -f test1 benchmark

.PHONY: default clean
