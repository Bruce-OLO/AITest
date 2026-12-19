CXX ?= g++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -pedantic
TARGET := hello

.PHONY: all run test clean

all: $(TARGET)

$(TARGET): main.cpp
	$(CXX) $(CXXFLAGS) -o $@ main.cpp

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	@stdout_file=$$(mktemp) || exit 1; \
	stderr_file=$$(mktemp) || { rm -f "$$stdout_file"; exit 1; }; \
	expected_file=$$(mktemp) || { rm -f "$$stdout_file" "$$stderr_file"; exit 1; }; \
	./$(TARGET) >"$$stdout_file" 2>"$$stderr_file"; \
	exit_code=$$?; \
	printf 'Hello, World!\n' >"$$expected_file"; \
	status=0; \
	if [ "$$exit_code" -ne 0 ]; then \
		echo "FAIL: exit code $$exit_code (expected 0)" >&2; \
		status=1; \
	fi; \
	if [ -s "$$stderr_file" ]; then \
		echo "FAIL: stderr is not empty" >&2; \
		cat "$$stderr_file" >&2; \
		status=1; \
	fi; \
	if ! cmp -s "$$expected_file" "$$stdout_file"; then \
		echo "FAIL: stdout bytes do not match expected bytes (Hello, World! + LF)" >&2; \
		status=1; \
	fi; \
	rm -f "$$stdout_file" "$$stderr_file" "$$expected_file"; \
	if [ "$$status" -eq 0 ]; then \
		echo "PASS: stdout matches expected bytes (Hello, World! + LF), stderr is empty, exit code is 0"; \
	fi; \
	exit $$status

clean:
	rm -f $(TARGET) *.o *.out a.out stdout.txt stderr.txt .test-*
