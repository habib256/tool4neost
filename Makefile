# tool4neost : chaque outil a son dossier et son propre Makefile.
.NOTPARALLEL:
.PHONY: all tosFileCommander disk test bench clean

all: tosFileCommander

tosFileCommander:
	$(MAKE) -C $@

disk test bench clean:
	$(MAKE) -C tosFileCommander $@
