CXX ?= g++
# FAST needs an AVX-512 CPU (8 runs per step). SCALAR runs on any x86-64 with AVX2+FMA.
FAST = -O3 -march=native -mprefer-vector-width=512 -ffp-contract=off -Wno-psabi -Isim
SCALAR = -O3 -mavx2 -mfma -ffp-contract=off -Isim
B = build
TOOLS = $(B)/check $(B)/trace $(B)/lead $(B)/pose

tools: $(TOOLS)
search: tools $(B)/search
all: tools search

$(B)/sim.o: sim/sim.cpp sim/sim.h sim/trig.h | $(B)
	$(CXX) $(SCALAR) -c -o $@ $<
$(B)/batch.o: sim/batch.cpp sim/sim.cpp sim/sim.h sim/trig.h | $(B)
	$(CXX) $(FAST) -c -o $@ $<
$(TOOLS): $(B)/%: tools/%.cpp $(B)/sim.o sim/seq.h
	$(CXX) $(SCALAR) -o $@ $< $(B)/sim.o
$(B)/search: approaches/beam-search/search.cpp $(B)/batch.o sim/seq.h
	$(CXX) $(FAST) -o $@ $< $(B)/batch.o
$(B)/rolling: approaches/rolling-horizon/rolling.cpp $(B)/batch.o sim/seq.h
	$(CXX) $(FAST) -o $@ $< $(B)/batch.o
$(B)/speed_limit: tools/speed_limit.cpp $(B)/sim.o sim/seq.h
	$(CXX) $(SCALAR) -o $@ $< $(B)/sim.o
$(B)/test_pause: tests/test_pause.cpp $(B)/sim.o
	$(CXX) $(SCALAR) -o $@ $< $(B)/sim.o
$(B)/test_batch: tests/test_batch.cpp $(B)/batch.o
	$(CXX) $(FAST) -o $@ $< $(B)/batch.o
$(B)/test_trig: tests/test_trig.cpp sim/batch.cpp sim/sim.cpp sim/trig.h | $(B)
	$(CXX) $(FAST) -o $@ $< -lquadmath
$(B):
	mkdir -p $@

# every archived run must finish in the simulator at the time in its file name
verify: tools
	python3 tools/leaderboard.py --check
leaderboard: tools
	python3 tools/leaderboard.py
players: tools
	python3 tools/make_player.py --all
test: verify $(B)/test_pause
	$(B)/test_pause
test-fast: $(B)/test_batch $(B)/test_trig
	$(B)/test_batch
	$(B)/test_trig
.PHONY: tools search all verify leaderboard players test test-fast
