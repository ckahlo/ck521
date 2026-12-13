# ck521r1 -- Java Card (Secure Element)

Reference curve definition, a minimal demonstrator applet, and a build.

## Files
- `src/net/vx4/ck521/CK521R1.java`     -- explicit ck521r1 domain parameters (p, A, B, G, n, cofactor)
                        as 66-octet big-endian arrays; `applyTo(ECKey)` loads them.
- `src/net/vx4/ck521/CK521Applet.java` -- minimal applet: builds a 521-bit EC key pair on ck521r1 at
                        install and returns the public point W on INS 0x01.
- `Makefile`, `build.xml`, `install-deps.sh` -- build (ant-javacard).

## Requirements
- A Secure Element that supports `ALG_EC_FP` with **explicit** 521-bit domain
  parameters: NXP P71 (primary), SN220 (fallback). Fixed-function SEs (e.g.
  SE051) cannot load a custom curve.
- Java Card Classic >= 3.0.4 (needs `KeyBuilder.LENGTH_EC_FP_521` and the
  explicit-parameter setters `setFieldFP/setA/setB/setG/setR/setK`).
- Host: a JDK able to run the JC 3.0.5 converter (Java 8) and Apache Ant.

## Build
```
make deps     # fetch ant-javacard, a JC SDK mirror and gp.jar (into ./.tools, ./.jckit)
make build    # compile + convert -> ck521.cap
make install  # optional: install onto a connected card (needs reader + card)
```
`make deps` downloads from GitHub onto your machine; nothing is redistributed in
this repo. The Java Card SDK is pulled from a public mirror and stays under
Oracle's license (your acceptance). On macOS: `brew install ant temurin@8` and
point `JAVA_HOME` at the Java 8 home for the converter.

AIDs in `build.xml` use the ISO 7816-5 RID `D2 76 00 00 93` (registered to
Kahlo/VX4) plus a PIX -- adjust as needed.

## Integration note
For a full application, wire the curve into SmartPGP (branch `javacard-3.0.4`):
add the ck521r1 OID + byte arrays to `ECConstants.java` and an `ECParams` entry
to `ECCurves.java`. The current master/`javacard-3.1` uses only
`NamedParameterSpec` and cannot carry a custom curve.
