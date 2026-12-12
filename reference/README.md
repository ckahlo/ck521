# Reference arithmetic

Correctness-first, portable reference implementations. Not speed-optimised -- their
job is to be obviously correct and to serve as the oracle for the `../impl/` targets.

- `c/fp521_ref.c` -- portable CIOS Montgomery (9x64, __int128): to/from-Montgomery,
  add, sub, mul, Fermat inverse, square root. Self-test reproduces Gy from (p,A,B).
  Build: `gcc -O2 -o fp521_ref c/fp521_ref.c && ./fp521_ref`.
- `go/fp521.go` -- same in Go (math/bits), offline self-test.
- `fieldarith/ck521r1-montgomery.md` -- Montgomery constants (64- and 32-bit) and
  per-architecture notes; the drop-in values for a generated field.
