#!/bin/sh
# Host tests of the core (pure Java): plain javac and java, nothing downloaded.
set -eu
cd "$(dirname "$0")"
rm -rf build/test
mkdir -p build/test
javac -Xlint:all -Werror -encoding UTF-8 -d build/test \
    $(find src/org/galtzagorriak/zarata/core test -name '*.java')
java -cp build/test org.galtzagorriak.zarata.core.CoreTest
