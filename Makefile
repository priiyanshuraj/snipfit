CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
PREFIX ?= /usr/local

.PHONY: all install demo test clean
all: snipfit

snipfit: main.cpp image.hpp solver.hpp
	$(CXX) -std=c++20 $(CXXFLAGS) main.cpp $(LDFLAGS) -o $@

install: snipfit
	install -Dm755 snipfit "$(DESTDIR)$(PREFIX)/bin/snipfit"

demo: snipfit
	./snipfit fit demo.fit --run

test: snipfit
	bash test.sh

clean:
	rm -f snipfit
