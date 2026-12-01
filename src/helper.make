ZIPDIR = .
T386_REPO = https://github.com/hchunhui/tiny386
T386_COMMIT = 3fededf43d780e238d88fcacd7d7a488a2a0a4a8

.PHONY: all patch
all: tiny386_src

tiny386_src:
	git clone $(T386_REPO) $@
	cd $@ && git checkout -q $(T386_COMMIT)

patch: tiny386_src
	test ! -s tiny386.patch || patch -p1 -d tiny386_src < tiny386.patch
