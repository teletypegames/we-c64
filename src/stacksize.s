; The C stack size, for the CI build (cl65 links it like the Makefile's
; -D __STACKSIZE__ did): 0x600 bytes.
.export __STACKSIZE__ : absolute = $0600
