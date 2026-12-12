# ck521r1 -- Java Card (Secure Element)

Reference curve definition plus a minimal demonstrator applet.

## Files
- `CK521R1.java`     -- explicit ck521r1 domain parameters (p, A, B, G, n, cofactor)
                        as 66-octet big-endian arrays; `applyTo(ECKey)` loads them.
- `CK521Applet.java` -- minimal applet: builds a 521-bit EC key pair on ck521r1 at
                        install and returns the public point W on INS 0x01.

## Requirements
- A Secure Element that supports `ALG_EC_FP` with **explicit** 521-bit domain
  parameters: NXP P71 (primary), SN220 (fallback). Fixed-function SEs (e.g.
  SE051) cannot load a custom curve.
- Java Card Classic >= 3.0.4 (needs `KeyBuilder.LENGTH_EC_FP_521` and the
  explicit-parameter setters `setFieldFP/setA/setB/setG/setR/setK`).

## Build (sketch)
Compile against the Java Card API, convert to a CAP, install with GlobalPlatformPro:
```
# javac -classpath <jc_api.jar> -source 7 -target 7 net/vx4/ck521/*.java
# converter -exportpath <jc_exports> -classdir <classes> \
#   -applet <AID> net.vx4.ck521.CK521Applet net.vx4.ck521 <pkgAID> 1.0
# gp --install ck521.cap
```
AID: derive package/instance AID from ISO 7816-5 RID `D2 76 00 00 93`
(registered to Kahlo/VX4) plus a chosen PIX.

## Integration note
For a full application, wire the curve into SmartPGP (branch `javacard-3.0.4`):
add the ck521r1 OID + byte arrays to `ECConstants.java` and an `ECParams` entry
to `ECCurves.java`. The current master/`javacard-3.1` uses only
`NamedParameterSpec` and cannot carry a custom curve.
