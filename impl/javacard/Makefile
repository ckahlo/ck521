# SPDX-License-Identifier: Apache-2.0
# ck521r1 Java Card applet build.
#
# Prerequisites (host): a JDK able to run the Java Card converter (JC 3.0.5 -> Java 8)
# and Apache Ant. `make deps` fetches ant-javacard, a JC SDK mirror and GlobalPlatformPro
# from GitHub into ./.tools and ./.jckit on THIS machine (nothing is redistributed in the repo).
#
# Targets:
#   make deps      fetch build dependencies (ant-javacard, JC SDK, gp.jar)
#   make build     compile + convert -> ck521.cap
#   make install   install ck521.cap onto a connected card (needs reader + card)
#   make clean     remove build artefacts

ANT      ?= ant
# GlobalPlatformPro needs Java 11+, but the JC 3.0.5 converter needs Java 8.
# Keep the build on Java 8 (PATH java / JAVA_HOME) and point GP_JAVA at a JDK >= 11.
GP_JAVA  ?= java
GP       ?= $(GP_JAVA) -jar .tools/gp.jar

.PHONY: all deps build install clean
all: build

deps:
	./install-deps.sh

build:
	$(ANT) -f build.xml cap

install: build
	$(GP) --install ck521.cap

clean:
	$(ANT) -f build.xml clean
	rm -rf build ck521.cap
