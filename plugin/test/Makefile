# Host replay test of the state machine (macOS/Linux cc). Run: make -C test
SIM = $(or $(TMPDIR),/tmp)/rtl_sim
run: $(SIM)
	$(SIM)
$(SIM): sim.c ../main.c ../lockscreen.c ../theme.c ../default_config.h
	cc -std=gnu11 -DRTL_HOST_TEST -DRTL_VERSION='"test"' -DRTL_AUTOBOOT=1 -Wall -Wno-unused-function -idirafter $(VITASDK)/arm-vita-eabi/include -o $@ sim.c
.PHONY: run
