CC ?= cc
PYTHON ?= python3
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
CPPFLAGS ?=
LDFLAGS ?=

APP_SOURCES = src/main.c src/driver.c src/source.c src/lexer.c src/ast.c src/parser.c
APP_HEADERS = src/driver.h src/source.h src/lexer.h src/ast.h src/parser.h

.PHONY: all test clean
all: build/fastc

build:
	mkdir -p build

build/fastc: $(APP_SOURCES) $(APP_HEADERS) | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc $(APP_SOURCES) $(LDFLAGS) -o $@

build/test_source: tests/test_source.c src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_source.c src/source.c $(LDFLAGS) -o $@

build/test_lexer: tests/test_lexer.c src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_lexer.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/test_tokens: tests/test_tokens.c src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_tokens.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/test_ast: tests/test_ast.c src/ast.c src/ast.h src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_ast.c src/ast.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/test_parser: tests/test_parser.c src/parser.c src/parser.h src/ast.c src/ast.h src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_parser.c src/parser.c src/ast.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/probe: tools/probe.c src/parser.c src/parser.h src/ast.c src/ast.h src/scope.c src/scope.h src/types.c src/types.h src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CFLAGS) -Isrc -o $@ tools/probe.c src/parser.c src/ast.c src/scope.c src/types.c src/lexer.c src/source.c

build/test_modules: tests/test_modules.c src/modules.c src/modules.h src/parser.c src/parser.h src/ast.c src/ast.h src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_modules.c src/modules.c src/parser.c src/ast.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/test_types: tests/test_types.c src/types.c src/types.h src/ast.c src/ast.h src/lexer.c src/lexer.h src/parser.c src/parser.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_types.c src/types.c src/parser.c src/ast.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/test_scope: tests/test_scope.c src/scope.c src/scope.h src/types.c src/types.h src/parser.c src/parser.h src/ast.c src/ast.h src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_scope.c src/scope.c src/types.c src/parser.c src/ast.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/test_interface: tests/test_interface.c src/interface.c src/interface.h src/interface_io.c src/interface_io.h src/modules.h src/scope.c src/scope.h src/types.c src/types.h src/parser.c src/parser.h src/ast.c src/ast.h src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_interface.c src/interface.c src/interface_io.c src/scope.c src/types.c src/parser.c src/ast.c src/lexer.c src/source.c $(LDFLAGS) -o $@

build/test_fingerprint: tests/test_fingerprint.c src/fingerprint.c src/fingerprint.h src/interface.c src/interface.h src/scope.c src/scope.h src/types.c src/types.h src/parser.c src/parser.h src/ast.c src/ast.h src/lexer.c src/lexer.h src/source.c src/source.h | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Isrc tests/test_fingerprint.c src/fingerprint.c src/interface.c src/scope.c src/types.c src/parser.c src/ast.c src/lexer.c src/source.c $(LDFLAGS) -o $@

test: build/fastc build/test_source build/test_lexer build/test_tokens build/test_ast build/test_parser build/test_scope build/test_types build/test_modules build/test_interface build/test_fingerprint
	./build/test_source
	./build/test_lexer
	./build/test_tokens
	./build/test_ast
	./build/test_parser
	./build/test_scope
	./build/test_types
	./build/test_modules
	./build/test_interface
	./build/test_fingerprint
	$(PYTHON) -m unittest discover -s tests -p 'test_cli.py' -v

clean:
	rm -rf build
