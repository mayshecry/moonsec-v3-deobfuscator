CC ?= cc
CPPFLAGS += -Isrc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic
LDLIBS += -lm

TARGET := moonsec-deobfuscator
SOURCES := $(sort $(wildcard src/*.c))
TEST_TARGET := parser_smoke
TEST_SOURCES := tests/parser_smoke.c src/ast.c src/lexer.c src/parser.c src/walk.c src/util.c

.PHONY: all clean test

all: $(TARGET)

$(TARGET): $(SOURCES)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(SOURCES) $(LDLIBS)

$(TEST_TARGET): $(TEST_SOURCES)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(TEST_SOURCES) $(LDLIBS)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	rm -f $(TARGET) $(TEST_TARGET) src/*.o *.o
