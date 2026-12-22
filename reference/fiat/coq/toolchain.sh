#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
#
# Builds the proof toolchain from its GitHub sources into ./work/prefix:
# OCaml 4.14.x, findlib 1.9.8, zarith 1.14, dune 3.14.0, Coq 8.20.1.
# No root, no opam. Needs git, make, a C compiler, m4 and the GMP headers.
# About four minutes on eight cores.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; W="${CK521_COQ_WORK:-$HERE/work}"; P="$W/prefix"; L="$W/toolchain.log"
mkdir -p "$P" "$W/src"; cd "$W/src"
export PATH="$P/bin:$PATH" OCAMLPATH="$P/lib/ocaml/site-lib:$P/lib"
J=${J:-$(nproc 2>/dev/null || echo 2)}
stage() { echo "=== $(date +%H:%M:%S) $*" | tee -a "$L"; }
run() { ( "$@" ) >> "$L" 2>&1 || { echo "FAILED: $*" | tee -a "$L"; tail -30 "$L"; exit 1; }; }
clone() { [ -d "$3/.git" ] || run git clone -q --depth 1 --branch "$2" "$1" "$3"; }

if [ ! -x "$P/bin/ocamlopt" ]; then
  OT=${OCAML_TAG:-$(git ls-remote --tags https://github.com/ocaml/ocaml 'refs/tags/4.14.*' | sed 's#.*refs/tags/##' | grep -E '^4\.14\.[0-9]+$' | sort -V | tail -1)}
  stage "OCaml $OT"
  clone https://github.com/ocaml/ocaml.git "$OT" ocaml
  cd ocaml
  # -std=gnu17: GCC 15 and later default to C23, which older C sources do not expect
  run ./configure --prefix="$P" CC="gcc -std=gnu17" --disable-ocamldoc --disable-ocamltest
  run make -j"$J" world.opt
  run make install
  cd ..
fi
ocamlopt -version | tee -a "$L"

if [ ! -x "$P/bin/ocamlfind" ]; then
  stage "findlib 1.9.8"
  clone https://github.com/ocaml/ocamlfind.git findlib-1.9.8 ocamlfind
  cd ocamlfind
  run ./configure -bindir "$P/bin" -sitelib "$P/lib/ocaml/site-lib" -config "$P/etc/findlib.conf" -mandir "$P/man" -no-custom
  run make all
  run make opt
  # the git tree has no pre-built man pages; their copy step fails and is ignored
  ( make install >> "$L" 2>&1 ) || true
  cd ..
fi
ocamlfind list 2>/dev/null | grep -E '^findlib ' | tee -a "$L" || { echo "FAILED: findlib" | tee -a "$L"; exit 1; }

if ! ocamlfind query zarith >/dev/null 2>&1; then
  stage "zarith 1.14"
  clone https://github.com/ocaml/Zarith.git release-1.14 zarith
  cd zarith
  run ./configure
  run make
  run make install
  cd ..
fi
ocamlfind query -format '%p %v' zarith | tee -a "$L"

if [ ! -x "$P/bin/dune" ]; then
  stage "dune 3.14.0"
  clone https://github.com/ocaml/dune.git 3.14.0 dune
  cd dune
  run make release
  run make install PREFIX="$P"
  cd ..
fi
dune --version | tee -a "$L"

if [ ! -x "$P/bin/coqc" ]; then
  stage "Coq 8.20.1"
  clone https://github.com/coq/coq.git V8.20.1 coq
  cd coq
  run ./configure -prefix "$P"
  run make dunestrap
  run dune build -p coq-core,coq-stdlib -j "$J"
  run dune install --prefix="$P" coq-core coq-stdlib
  cd ..
fi
coqc --version | tee -a "$L"
stage "TOOLCHAIN DONE"
