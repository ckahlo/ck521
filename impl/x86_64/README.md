# ck521r1 — x86-64 / amd64 (sample implementation template)

**Status: TEMPLATE / TODO.** Placeholder for a platform-optimised field/curve
implementation. Field constants and the correctness oracle are in
`../../reference/fieldarith/ck521r1-montgomery.md` and `../../reference/`.
Validate any implementation against `../../test-vectors/ck521r1-kat.json`
and `tools/verify521.py`.

- Representation: 9 x 64-bit limbs, R = 2^576.
- Core: `MULX` (BMI2) with twin carry chains `ADCX`/`ADOX` (ADX); fallback `MUL`+`ADC`.
- This is the pattern gnark-crypto/goff emit for amd64; generate and drop in here.

