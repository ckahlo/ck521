#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Fetch build dependencies for the ck521r1 Java Card applet onto THIS machine.
# Nothing here is redistributed in the repo; the Oracle Java Card SDK is pulled
# from a public mirror and remains under Oracle's license -- your acceptance.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p .tools .jckit

echo ">> ant-javacard task"
curl -fsSL -o .tools/ant-javacard.jar \
  https://github.com/martinpaljak/ant-javacard/releases/latest/download/ant-javacard.jar

echo ">> GlobalPlatformPro (optional, for 'make install')"
curl -fsSL -o .tools/gp.jar \
  https://github.com/martinpaljak/GlobalPlatformPro/releases/latest/download/gp.jar || \
  echo "   (gp.jar optional - skipped)"

echo ">> Java Card SDK mirror (JC 3.0.5u3)"
# build.xml expects the kit at .jckit/sdks/jc305u3_kit.
if [ ! -d .jckit/sdks/jc305u3_kit ]; then
  rm -rf .jckit/sdks
  git clone --depth 1 https://github.com/martinpaljak/oracle_javacard_sdks .jckit/sdks
fi

echo
echo "deps ready."
echo "Host still needs: a JDK that runs the JC 3.0.5 converter (Java 8) and Apache Ant."
echo "  macOS:  brew install ant temurin@8   (point JAVA_HOME at the Java 8 home for the build)"
echo "Then:   make build"
