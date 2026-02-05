CC:= gcc
CFLAGS:=-Wall
LDFLAGS:=

ALL_CSRC:= cmine.c
ALL_COBJ:= $(ALL_CSRC:.c=.o)
ALL_CDEP:= $(ALL_CSRC:.c=.d)

cmine: $(ALL_COBJ)
	@echo 'Linking $@ ...'
	@$(CC) $^ $(LDFLAGS) -o $@

%.d:%.c
	@echo '  Making dependencies for file $(notdir $<)'
	@$(CC) -M -E $(CFLAGS) $< > $@.tmp
	@echo -n "$@ " > $@
	@cat $@.tmp >> $@
	@rm -f $@.tmp

%.o:%.c
	@echo 'Compiling file $<'
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@-rm -f $(ALL_COBJ)
	@-rm -f $(ALL_CDEP)
	@-rm -f cmine
