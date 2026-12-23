CXX ?= c++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2 -g

LIB_SOURCES := $(filter-out src/main.cpp,$(wildcard src/*.cpp))
LIB_OBJECTS := $(LIB_SOURCES:src/%.cpp=build/%.o)
TEST_OBJECTS := $(patsubst tests/%.cpp,build/tests/%.o,$(wildcard tests/*.cpp))

all: bminor

bminor: build/main.o $(LIB_OBJECTS)
	$(CXX) $(CXXFLAGS) $^ -o $@

build/run_tests: $(TEST_OBJECTS) $(LIB_OBJECTS)
	$(CXX) $(CXXFLAGS) $^ -o $@

build/%.o: src/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

build/tests/%.o: tests/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -MP -Isrc -c $< -o $@

test: build/run_tests
	./build/run_tests

clean:
	rm -rf build bminor

-include $(wildcard build/*.d build/tests/*.d)

.PHONY: all test clean
