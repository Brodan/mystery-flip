UFBT ?= venv/bin/ufbt
TEST_BIN := dist/test_protocol

.PHONY: help build launch test

help:
	@echo "make build   build the Flipper app"
	@echo "make launch  build, install and open it on a connected Flipper (quit qFlipper first)"
	@echo "make test    test the link protocol on this computer"

build:
	$(UFBT)

launch:
	$(UFBT) launch

$(TEST_BIN): test/test_protocol.c mg_protocol.c mg_protocol.h
	@mkdir -p $(@D)
	$(CC) -O2 -Wall -Wextra test/test_protocol.c mg_protocol.c -o $@

# One process per sensor mode, all at once. Fails if any of them fails.
test: $(TEST_BIN)
	@pids=""; for mode in 0 1 2; do $(TEST_BIN) $$mode & pids="$$pids $$!"; done; \
	status=0; for pid in $$pids; do wait $$pid || status=1; done; exit $$status
