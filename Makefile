CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -g -Wall -Wextra -Wpedantic
CPPFLAGS ?= -Isrc

BUILD_DIR := build
TARGET := $(BUILD_DIR)/snake
TEST_BIN := $(BUILD_DIR)/snake_tests

CORE_SRCS := src/rng.cpp src/game.cpp src/scheduler.cpp src/input.cpp src/render.cpp
APP_SRCS := src/cli.cpp src/terminal.cpp src/main.cpp

CORE_OBJS := $(CORE_SRCS:src/%.cpp=$(BUILD_DIR)/%.o)
APP_OBJS := $(APP_SRCS:src/%.cpp=$(BUILD_DIR)/%.o)
TEST_OBJS := $(BUILD_DIR)/test_main.o

DEPS := $(CORE_OBJS:.o=.d) $(APP_OBJS:.o=.d) $(TEST_OBJS:.o=.d)

all: $(TARGET)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: src/%.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/test_main.o: tests/test_main.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(TARGET): $(CORE_OBJS) $(APP_OBJS)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_BIN): $(TEST_OBJS) $(CORE_OBJS)
	$(CXX) $(CXXFLAGS) $^ -o $@

test: $(TARGET) $(TEST_BIN)
	./$(TEST_BIN)
	sh tests/test_cli.sh ./$(TARGET)

test-pty: $(TARGET)
	python3 tests/pty_smoke.py ./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)

.PHONY: all test test-pty clean
