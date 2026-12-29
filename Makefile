CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
PREFIX ?= /usr/local

.PHONY: all install demo test clean
all: snipfit

snipfit: main.cpp image.hpp solver.hpp quick.hpp discovery.hpp tuning.hpp evidence.hpp serial.hpp pr.hpp pr-detail.hpp pr-history.hpp pr-optimize.hpp stack.hpp pr-fleet.hpp fixture.inc
	$(CXX) -std=c++20 $(CXXFLAGS) main.cpp $(LDFLAGS) -o $@

fixture.inc: bundle.sh demo.fit demo.cpp demo.ld build.sh lookup.cpp vectors.cpp
	sh bundle.sh > fixture.inc.tmp && mv fixture.inc.tmp fixture.inc

install: snipfit
	install -Dm755 snipfit "$(DESTDIR)$(PREFIX)/bin/snipfit"

demo: snipfit
	./snipfit fit demo.fit --run

test: snipfit
	bash test.sh
	bash pr-test.sh
	bash enterprise-test.sh
	bash stack-fleet-test.sh

clean:
	rm -f snipfit fixture.inc
