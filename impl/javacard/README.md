# ck521r1 — Java Card (Secure Element) (sample implementation template)

**Status: TEMPLATE / TODO.** Placeholder for a platform-optimised field/curve
implementation. Field constants and the correctness oracle are in
`../../reference/fieldarith/ck521r1-montgomery.md` and `../../reference/`.
Validate any implementation against `../../test-vectors/ck521r1-kat.json`
and `tools/verify521.py`.

- Target SEs: NXP P71 (primary), SN220 (fallback). Needs ALG_EC_FP with EXPLICIT
  521-bit domain parameters (setFieldFP/setA/setB/setG/setR/setK).
- Not NamedParameterSpec -- curve must be installed via explicit byte arrays
  (p, a, b, G, n, cofactor) + an OID. See SmartPGP branch javacard-3.0.4 for the
  ECConstants.java / ECCurves.java integration pattern.
- Field arithmetic runs on the SE crypto coprocessor, not this template; this dir
  holds the applet-side domain-parameter wiring and AID/OID notes.

