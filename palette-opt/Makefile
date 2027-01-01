palette-opt: main.o playpal.o
	$(CC) $(LDFLAGS) -o $@ $+

mix16: mix16.o playpal.o
	$(CC) $(LDFLAGS) -o $@ $+ -lm

clean:
	rm -f palette-opt mix16 *.o

