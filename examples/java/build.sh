#!/bin/bash
# frank-dev — the Java examples' classes, against miniJVM's class library
# (lang/java/build.sh makes build-lang/minijvm_rt.jar): examples/java/build.sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
RT=../../build-lang/minijvm_rt.jar
V=$(javac -version 2>&1 | sed 's/javac \([0-9]*\).*/\1/')
if [ "$V" = 1 ]; then javac -nowarn -bootclasspath "$RT" -encoding utf-8 -d . *.java
else javac -nowarn --release 8 -cp "$RT" -encoding utf-8 -d . *.java; fi
ls *.class
