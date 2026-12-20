S = ../src/lang.c ../src/taicfg.c ../src/settings.c ../src/themes.c ../src/applist.c ../src/version.c
run: $(S) test.c ../src/*.h ../src/lang/*.h ../../plugin/default_config.h ../../plugin/theme.c ../../themes/shipped.h
	cc -std=gnu11 -Wall -Wextra -g -fsanitize=address,undefined -o $(TMPDIR)/rtl_companion_test test.c $(S) -lz
	$(TMPDIR)/rtl_companion_test
