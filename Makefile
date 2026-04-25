default: test1

test1: test1.cpp SmallSet.h
	g++ -O3 -Wall -g -o$@ $<

clean:
	rm test1

.PHONY: default clean
