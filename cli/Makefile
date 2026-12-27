CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic -std=c++20
LDFLAGS ?=

SRCS = main.cpp chess.cpp uci_client.cpp
OBJS = $(SRCS:.cpp=.o)
TARGET = adjourn-cli

TEST_SRCS = tests.cpp chess.cpp uci_client.cpp
TEST_TARGET = adjourn-tests

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(TEST_TARGET): $(TEST_SRCS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	rm -f $(OBJS) $(TARGET) $(TEST_TARGET)

.PHONY: all test clean
