---
title: >-
  ck521: Rigid Generation of Short-Weierstrass Elliptic Curves for Secure Elements
abbrev: ck521
docname: draft-kahlo-ck521-00
category: info
ipr: trust200902
area: Security
workgroup: Independent Submission
submissiontype: independent
keyword:
  - elliptic curve
  - rigidity
  - nothing-up-my-sleeve
  - verifiable randomness
  - secure element
  - short Weierstrass
stand_alone: yes
pi: [toc, sortrefs, symrefs, comments]
author:
  -
    ins: C. Kahlo
    name: Christian Kahlo
    org: VX4.NET
    email: ck@vx4.de
    uri: https://github.com/ckahlo/ck521
normative:
  SEC1:
    title: "SEC 1: Elliptic Curve Cryptography, Version 2.0"
    author:
      - org: Standards for Efficient Cryptography Group (SECG)
    date: 2009
  FIPS186-5:
    title: "Digital Signature Standard (DSS)"
    author:
      - org: National Institute of Standards and Technology (NIST)
    seriesinfo:
      FIPS: 186-5
    date: 2023
informative:
  RFC5639:
  RFC6979:
  SafeCurves:
    title: "SafeCurves: choosing safe curves for elliptic-curve cryptography"
    author:
      - name: Daniel J. Bernstein
      - name: Tanja Lange
    date: 2013
  Watkins2004:
    title: "Class numbers of imaginary quadratic fields"
    author:
      - name: Mark Watkins
    seriesinfo:
      Math. Comp.: "73 (2004), 907-938"
    date: 2004
  SakaiSakurai2005:
    title: "Simple Power Analysis on Fast Modular Reduction with NIST Recommended Elliptic Curves"
    author:
      - name: Yasuyuki Sakai
      - name: Kouichi Sakurai
    seriesinfo:
      ICICS: "2005, LNCS 3783, pp. 169-180"
    target: https://doi.org/10.1007/11602897_15
    date: 2005
  BelaidRivain2021:
    title: "High Order Side-Channel Security for Elliptic-Curve Implementations"
    author:
      - name: Sonia Belaid
      - name: Matthieu Rivain
    seriesinfo:
      IACR ePrint: "2021/1580"
    target: https://eprint.iacr.org/2021/1580
    date: 2021
  GoldwasserKilian1986:
    title: "Almost All Primes Can Be Quickly Certified"
    author:
      - name: Shafi Goldwasser
      - name: Joe Kilian
    seriesinfo:
      STOC: "1986, pp. 316-329"
    date: 1986
  AtkinMorain1993:
    title: "Elliptic Curves and Primality Proving"
    author:
      - name: A. O. L. Atkin
      - name: Francois Morain
    seriesinfo:
      Math. Comp.: "61 (1993), 29-68"
    date: 1993

--- abstract

This document specifies ck521, a rigid, deterministic procedure for generating
elliptic curves in short-Weierstrass form over a prime field of a chosen size,
for the deployment class that cannot use any other form: secure elements and hardware
accelerators whose standard APIs expose short-Weierstrass arithmetic only. The
procedure treats structure-freeness (nothing-up-my-sleeve) as a single goal for
every parameter and chooses, per parameter, the mechanism that achieves it with
the least residual designer freedom: the field prime p and the coefficient A
are derived from the constant pi through one common seed (verifiable
pseudo-randomness), because for either a minimal choice would reintroduce
structure; the coefficient B is the minimal value satisfying a fully
pre-committed acceptance predicate, which is both structure-free and maximally
rigid against grinding. The predicate requires a prime group order, a
prime-order quadratic twist, a large CM discriminant and n = 3 (mod 4). The
procedure is normative; its free inputs are the field size and a published
name tag. Appendix A gives ck521r1, a 521-bit curve produced by the procedure,
as a worked and fully verified instance, with its domain parameters, proofs,
functional test vectors and implementation status on commercial secure
elements. Any other run under a different tag or size yields another curve
with the same structural guarantees.

--- middle

# Introduction

ck521 is a procedure that generates elliptic curves in short-Weierstrass form
y^2 = x^3 + A*x + B over a prime field F_p of a chosen bit length L. The
instance in {{instance}} has L = 521.

## Why short-Weierstrass form: the secure-element constraint {#why-weierstrass}

The deployment class this document serves is the secure element (SE) and its
cryptographic accelerator, reached through the standard platform APIs -- Java
Card, GlobalPlatform, the eUICC profile, the vendors' native crypto libraries.
Those APIs expose elliptic-curve arithmetic as short-Weierstrass domain
parameters (p, A, B, G, n, h) and nothing else: Montgomery and (twisted)
Edwards curves have no entry point. The accelerator behind the API computes the
short-Weierstrass group law in hardware; a different curve form would need a
new native implementation inside the card operating system, and that means a
new OS release with a new Common Criteria evaluation -- a path open only to
the chip vendor, on the vendor's schedule, and closed to everyone who merely
develops for the platform.

Whoever has to work with these APIs, and cannot ship a re-certified operating
system, therefore has exactly one lever: the domain parameters. A new curve is
deployable on the installed base if, and only if, it is a short-Weierstrass
curve the existing API accepts as explicit parameters. That is the design
driver of this document; the short-Weierstrass form is not a preference but
the condition of being usable at all. Curves in other forms, whatever their
merits elsewhere, are not candidates for this deployment class.

The field size follows from the same constraint, as three ceilings that must
be kept apart: the silicon (the ECC unit of the NXP P71 computes up to 640
bits), the card operating system (JCOP 4 lists curve sizes up to 571 bits),
and the standard API (Java Card 3.0.5 defines LENGTH_EC_FP constants up to
521; a key object above that needs proprietary length support under NDA). 521
bits is therefore not the largest size the hardware computes but the largest
that can safely be assumed loadable through the standard API on the installed
base; {{impl-status}} lists the platforms on which ck521r1 runs unmodified.
Larger instances (571 and 640 bits were evaluated against the datasheets) are
within the procedure's scope and are a matter of the API ceiling, not of the
procedure.

The procedure combines three lineages deliberately: the field size of the
521-bit NIST regime, the "nothing-up-my-sleeve" (NUMS) discipline associated
with the Brainpool curves {{RFC5639}}, and the rigidity discipline advocated
by the SafeCurves project {{SafeCurves}}.

## Procedure and instance {#procedure-and-instance}

This document has two layers, and keeps them apart:

- The procedure ({{generation}}, {{criteria}}, {{verification}}) is normative.
  It fixes the seed construction, the hash, the derivation of p and A, the
  minimal-B search and the complete acceptance predicate. Its free inputs are
  the field size L and the name tag of {{generation}}; both MUST be published
  before the run.
  Every curve produced by the procedure from a published tag, and verified as
  in {{verification}}, has the structural properties this document claims:
  prime order with cofactor 1, a prime-order twist, a verifiably pseudo-random
  non-special prime, a large CM discriminant, n = 3 (mod 4), and no parameter
  with residual designer freedom.
- ck521r1 ({{instance}}) is one curve produced by that procedure
  with L = 521. It is given in full -- parameters, proofs, certificates, test
  vectors, implementation status -- as the worked instance, and to show that parameters with all of the
  required properties exist and are found within a short search. It is not a
  claim that this particular curve must be the one adopted: a run under another
  tag yields another candidate with the same guarantees, and the choice
  between conforming instances is a deployment decision, not a property of the
  procedure.

Where the text below says "ck521" it means the procedure and every curve it
produces; "ck521r1" means the instance.

## The central thesis: one goal, the right mechanism per parameter {#thesis}

Structure-freeness -- the "nothing-up-my-sleeve" (NUMS) property -- is the
single overarching requirement for every parameter of ck521: no parameter may
carry an unexplained or exploitable component, such as a special-form prime,
a hidden isomorphism hook (e.g. an engineered A = -3 relationship), or a
constant whose origin is not fully accounted for.

Crucially, structure-freeness does NOT require randomness; it requires that
every choice be fully explained. There are two routes to that:

- Verifiable pseudo-randomness: derive the value from a public, arbitrary
  constant (here, pi). Its provenance is the explanation.
- Minimality: take the smallest value satisfying a complete, pre-committed
  acceptance predicate. "The smallest value that qualifies" is itself the
  complete explanation -- and it leaves the designer no free bits, so it is
  also the strongest possible posture against grinding.

Minimality and structure-freeness are therefore complementary, not opposed: a
minimal parameter is structure-free. Prior "verifiably pseudo-random"
constructions such as {{RFC5639}} obtain structure-freeness from randomness
for all coefficients; ck521 instead applies, per parameter, the mechanism
that achieves structure-freeness with the least residual freedom -- using
minimality wherever it does not itself induce structure (because minimality
additionally removes the grinding surface), and falling back to verifiable
pseudo-randomness only where minimality WOULD induce structure:

- Field prime p: a minimal prime of the target size would be a near-power-of-
  two (special-form) prime, reintroducing exploitable field structure. p is
  therefore verifiably pseudo-random, and explicitly NOT a special-form prime.

- Coefficient A: a minimal or special A (e.g. 0, or an engineered A = -3
  relationship) risks special j-invariants, extra endomorphisms, or an
  isomorphism hook. A is therefore verifiably pseudo-random, not chosen for
  any special value. (For the final ck521r1, A/(-3) does happen to be a
  quadratic residue mod p, so the curve is incidentally F_p-isomorphic to an
  A = -3 curve. This is an available fast-arithmetic benefit, not a hook: A is
  fixed by the pi-seed, not selected for the relationship.)

- Coefficient B: with A fixed and the acceptance predicate of {{criteria}}
  excluding the structured cases (CM j-invariants, small embedding degree,
  and so on), a minimal B induces no exploitable structure. B is therefore
  the minimal qualifying value (B = 0xbfde for the final ck521r1):
  structure-free AND maximally rigid.

A verifiably pseudo-random B would also be structure-free, but it would
reintroduce a grinding surface -- the choice of seed and of the "first
acceptable seed" convention -- for the very coefficient that, with A fixed,
most directly determines the group order and the twist. Minimality closes
that surface: there is exactly one minimal acceptable B, and nothing to grind.

This per-parameter separation -- one goal, structure-freeness, served by the
mechanism that achieves it with the least residual freedom -- is, to the
authors' knowledge, the novel contribution of ck521. It is a tightrope walk,
and its anti-grinding half holds only under the pre-commitment condition of
{{predicate-binding}}.

ck521 is positioned as a long-term migration track, not a short-term drop-in.

Applicability. The curves are built for secure elements and their accelerators
({{why-weierstrass}}) but they are not limited to them: they run equally on an
IoT device's main CPU, a classical host, or a server. The SE accelerator shapes
the form; the curves are general-purpose.

Role in migration. ck521 serves two roles while post-quantum schemes reach the
field (which takes years, and is gated by deployment, not by the algorithms):
as the classical anchor of a post-quantum hybrid (e.g. ML-KEM-1024 + ck521),
adding classical defence-in-depth should a lattice assumption fall; and, where
post-quantum primitives do not yet fit the hardware, standalone, to buy
migration time. Standalone, it buys time against classical adversaries and
within the pre-quantum window only -- it is not itself post-quantum (see
{{threat-model}}). Independent review, including by national technical
authorities, is explicitly invited.

# Terminology

{::boilerplate bcp14-tagged}

Throughout, p is the field prime; F_p the prime field; E the curve
y^2 = x^3 + A*x + B over F_p; #E its order; n the (prime) order of the
subgroup generated by the base point G; h = #E / n the cofactor; and t the
trace of Frobenius, so that #E = p + 1 - t. E' denotes the quadratic twist of
E and #E' = p + 1 + t its order.

# Notation and Encoding

Field elements and scalars are integers in big-endian representation. For an
L-bit field, an element is encoded in ceil(L/8) octets (66 for L = 521).

Point encoding follows {{SEC1}}: the uncompressed form is 0x04 || X || Y; the
compressed form is 0x02 or 0x03 (according to the parity of Y) followed by X
(133 and 67 octets for L = 521).

# The ck521 Generation Procedure

## Generation procedure {#generation}

A curve is generated by the following deterministic procedure (reference
implementation `curvegen521.py`; see {{reproduction}}). The procedure takes two
inputs, the field size L in bits and the name tag of step 1; everything else is
fixed by this document. The same inputs reproduce p, i, A, B, n and G. The
values quoted for the instance ck521r1 ({{instance}}) are those of L = 521 and
tag ck521r1-20261210T2300Z.

1. Seed. The common seed is seed = ASCII(name) || 0x00 || C, where C is the
   512-bit integer C = round(frac(pi) * 2^512) -- the fractional part of pi
   scaled to 512 bits and rounded to the nearest integer (NOT truncated); a
   re-implementation that truncates obtains a different, smaller C and thus a
   different curve. C is encoded as 64 octets, big-endian. The first 512
   fractional bits of pi end in ...b5470917; the next bit is 1, so C ends in
   ...b5470918 (values below).
   name is the name tag: the curve name, a hyphen, and the UTC timestamp
   (YYYYMMDDThhmmZ) at which the curve is defined. The tag MUST be fixed and
   published before the search starts; it is the procedure's only free input.
   The prefix binds the name and the moment to the curve and separates domains;
   the pi part is auditable. A changed tag yields a different seed and thus a
   different curve. For the instance ck521r1 the tag is
   "ck521r1-20261210T2300Z" (defined 2026-12-10T23:00Z).

   ~~~
   C    = 243f6a8885a308d313198a2e03707344a4093822299f31d0082efa98ec4
          e6c89
          452821e638d01377be5466cf34e90c6cc0ac29b7c97c50dd3f84d5b5b54
          70918
   seed = "ck521r1-20261210T2300Z" || 0x00 || C   (87 octets)
   SHA-256(seed) =
          6638d93d11e3002d79ab7f614293980823d6bc9d2fa0172fbe21db23d97
          96d4a
   ~~~

2. Hash primitive. H(label, i, j) = SHA-512( seed || label || i (8-byte,
   big-endian) || j (4-byte, big-endian) ), with blocks j = 0, 1, 2, ...
   concatenated until enough octets are produced. H(label, i) denotes the
   big-endian integer formed from the leading octets: ceil(L/8) octets for
   label "P" and ceil(L/8) + 8 octets for label "A" (66 and 74 for L = 521).
   Labels are single ASCII octets.

3. Field prime p. p is the first L-bit prime with p = 3 (mod 4),
   derived from the common seed of step 1 under hash label "P", so that p and
   A share one pi-seed and differ only by label. For i = 0, 1, 2, ... the
   candidate is v = H("P", i) with bit L - 1 set and the two least-significant
   bits set to 1 (so v = 3 mod 4); v is accepted if it then has exactly L
   bits and is prime. For ck521r1 the first qualifying prime
   occurs at p-search index 350. p is verifiably pseudo-random: not a
   special-form (e.g. Mersenne/Solinas) prime, and carrying no exploitable
   field structure.

4. Coefficients A and B (one rigid search). The search scans an index i upward.
   At each i the candidate coefficients are A(i) = H("A", i) mod p and
   B(i) = i + 1 (the minimal-B rule: B is tied to the index, not seeded). The
   first i for which the curve y^2 = x^3 + A(i)*x + B(i) over F_p satisfies
   every criterion of {{criteria}} is adopted. For the final ck521r1 this
   first hit is at i = 49117, giving A = H("A", 49117) mod p and
   B = 0xbfde (= 49118). A is not engineered to any special value; incidentally
   A/(-3) is a quadratic residue mod p, so the curve is F_p-isomorphic to an
   A = -3 curve (fast-arithmetic benefit without A being chosen for it).

   A seeded (verifiably-random) B would also be structure-free but would
   reintroduce a grinding surface for the coefficient that most directly fixes
   the group order and twist; the minimal-B rule closes it (see
   {{design-philosophy}}).

5. Base point G. G is the point with the smallest non-negative x-coordinate for
   which a point exists, taken with even Y. For the final ck521r1, B is a
   quadratic non-residue mod p, so x = 0 carries no point; the smallest
   admissible x is X = 1, and (1, Y) with even Y lies on E. Because the
   cofactor is 1 (see {{parameters}}), every non-identity point generates the
   full group, so G has order n. In compressed SEC1 form the base point is
   0x02 || X, where X is the full 66-octet big-endian encoding of x = 1, i.e.
   0x02 || 00..01 (67 octets, the standard SEC1 length). The benefit of the
   smallest-x rule is the minimal x-value itself, not a shorter encoding: X = 1
   is the smallest admissible x, and the curve-equation term
   A\*X = A\*1 needs no multiplication -- as cheap as the x = 0 case would have
   been, but reached rigidly rather than by picking a small x.

Reference invocation (L = 521): `curvegen521.py --prefix "<name tag>"
--constant pi --b-minimal --twist-prime --emb-bound 100 --require-n3mod4` --
no --pseed and no --p-fixed, so p and A both derive from the one common seed.
For ck521r1 the tag is "ck521r1-20261210T2300Z". (The earlier PROTOTYPE used the
override path `--pseed "CK521-p" --abprefix "ck521r1-20261207T0010Z"
--ab-constant pi --p-fixed --a-fixed --b-minimal ...`; see {{curve-status}}.)

## Acceptance predicate {#criteria}

B (and hence the curve) is accepted if and only if ALL of the following hold.
This list is normative for every run of the procedure and is the predicate
referenced by {{predicate-binding}}:

- the group order #E is prime (so n = #E and the cofactor h = 1), proven (not merely
  probable);
- n = 3 (mod 4);
- the curve is not anomalous (n != p);
- the curve is not supersingular (t != 0);
- the embedding degree (multiplicative order of p modulo n) exceeds a fixed
  large bound, defeating MOV/Frey-Rueck transfer;
- j(E) is not a CM j-invariant of class number 1 (no small CM discriminant);
- the endomorphism/complex-multiplication structure is verified via
  ideal-order testing in the class group together with a class-number-1
  j-invariant check -- the class-group ideal-order test for a large CM field
  discriminant, analogous to the published re-derivation of P-256. For the
  final ck521r1 this is strengthened to a proof by the complete factorization
  of -D (see {{disc}}, {{cm-cert}});
- the quadratic twist E' has prime order (cofactor 1), proven. There is no
  weaker alternative and no search window: like every other criterion this
  one is simply part of the predicate, and the search runs to the first index
  that satisfies all of them. (The earlier prototype accepted a twist whose
  largest prime factor had at least 500 bits; that rule is history, recorded
  in {{curve-status}} and {{scan-log}}, and a curve accepted under it is not
  an instance of this procedure.) And
- the discriminant-derived value -D has no small square factor (bounded trial
  division); see {{disc}} for the precise, defensible claim.

Thresholds (reference run): the embedding degree must exceed 100
(`--emb-bound 100`); the twist order must be prime (`--twist-prime`); n = 3
(mod 4) is required (`--require-n3mod4`); the class-group test admits no
split-l ideal of order <= 2,000,000; and the -D square check uses trial
division up to 10^8.

# Verification {#verification}

An independent party re-derives and checks a curve produced by the procedure
as follows (reference: `verify521.py` and `order_proof.py`, {{reproduction}});
the values in parentheses are ck521r1's:

1. Re-run the generation procedure of {{generation}} from the published tag
   and confirm that it yields exactly the published p, A, B and G (for ck521r1:
   p at p-index 350, the curve at search index i = 49117). Because the
   procedure selects the first qualifying index, this re-run also establishes
   that no lower p-index and no lower search index satisfies the respective
   predicate.
2. Confirm the field prime p is prime -- proven, not merely probable
   (APR-CL, e.g. PARI `isprime`; or the published ECPP certificate,
   {{order-proof}}) -- exactly L bits (521 for ck521r1), with p = 3 (mod 4).
3. Confirm the curve is non-singular: 4\*A^3 + 27\*B^2 != 0 (mod p).
4. Confirm #E = n with h = 1. No point count is needed: G satisfies the
   curve equation, n is prime, n\*G = O and 2n > p + 1 + 2\*sqrt(p) together
   imply #E = n ({{order-proof}}; reference `order_proof.py`). An independent
   re-count (e.g. via SEA / `ellcard`) remains available as a cross-check.
5. Verify every criterion of {{criteria}} against the parameters, including
   that n and the twist order #E' = p + 1 + t are prime (proven; APR-CL or
   the published ECPP certificates, {{order-proof}}).
6. Re-verify the CM-discriminant proof (reference `cm_verify.py`,
   {{reproduction}}; certificate {{cm-cert}}): rebuild -D = 4p - t^2 from p and
   n; confirm the published factorization -D = q1 * q2 multiplies back to -D
   and that q1, q2 are proven prime (APR-CL) and distinct, so -D is squarefree;
   confirm D = t^2 - 4p = 1 (mod 4), so D_K = D is fundamental (conductor 1)
   and
   Z\[pi\] = O_K; and re-run the ideal-order test in Cl(D_K) to confirm
   h(O_K) > 10^7.

A conforming independent verification establishes structure (the parameters
are as claimed and meet the predicate). {{test-vectors}} additionally
establishes operation (the curve works as a group for ECDH and ECDSA).

## Order proof without point counting {#order-proof}

Step 4 above does not need a point count. The following facts, each checkable
with integer arithmetic alone, imply #E = n (reference: `order_proof.py`,
{{reproduction}}):

- (a) p is prime and p > 3;
- (b) the curve is non-singular (step 3);
- (c) G = (X, Y) satisfies the curve equation, so G is an affine point and
  G != O;
- (d) n is prime;
- (e) n\*G = O;
- (f) 2n > p + 1 + 2\*sqrt(p), checked exactly as 2n > p + 1 and
  (2n - p - 1)^2 > 4p.

By (c), (d) and (e) the point G has order exactly n, hence n divides #E. By
Hasse's theorem #E <= p + 1 + 2\*sqrt(p), which is below 2n by (f). The only
positive multiple of n below 2n is n itself, so #E = n and h = 1. The trace
is then t = p + 1 - n and the twist order is #E' = p + 1 + t. `order_proof.py`
additionally proves #E' by the same argument on the twist itself (for
p = 3 (mod 4): y^2 = x^3 + A\*x - B), independently
of the relation #E + #E' = 2p + 2.

Primality of p, n and #E' is proven by APR-CL (steps 2 and 5) and,
independently, by ECPP certificates {{GoldwasserKilian1986}} {{AtkinMorain1993}}
published with the parameters (for ck521r1: `params/ck521r1-ecpp.json`; generated with PARI
`primecert`, reference `ecpp_cert.py`). A certificate is a chain of steps
(N, t, s, a, (x, y)). With m = N + 1 - t, q = m / s,
b = y^2 - x^3 - a\*x (mod N) and P = (x, y), a step is accepted if all of the
following hold:

- gcd(N, 6) = 1 and t^2 < 4N;
- s divides m, and q > (N^(1/4) + 1)^2;
- gcd(4\*a^3 + 27\*b^2, N) = 1;
- s\*P is an affine point and q\*(s\*P) = O on y^2 = x^3 + a\*x + b modulo N,
  computed in affine coordinates with every inversion required to hit a unit
  modulo N.

If q is prime, an accepted step proves N prime: modulo every prime divisor l
of N the point s\*P has order q, so q <= (sqrt(l) + 1)^2; a composite N would
have a prime divisor l <= sqrt(N), contradicting the bound on q. The q of each
step is the N of the next; the last q is below 2^64 and is decided by the
Miller-Rabin test with the bases 2, 3, 5, ..., 37, which is deterministic in
that range. ECPP is randomized, so a re-generated certificate generally
differs; any chain that passes the checks above is a proof. `order_proof.py`
uses only the Python standard library: neither PARI nor SEA data is needed to
check this section.

# Security Considerations

## Epistemic status: three tiers of claims {#tiers}

This document keeps three kinds of claim distinct, and a reviewer should be
able to tell, for every security statement, which tier it is:

- Proof: proven facts about the instance -- the field prime p prime (by APR-CL
  and by a published ECPP certificate, not merely a probable prime), #E = n
  by the order proof of {{order-proof}}, n prime (cofactor 1), the twist prime
  (cofactor 1), the endomorphism verification by ideal-order testing
  ({{criteria}}).
- Bounded observation: empirical, scope-limited statements -- e.g.
  "structured lattices saw a documented but impractical result, unstructured
  constructions no successful attack to date"; and the prototype's scan log
  ({{scan-log}}), a null result within one bounded window. These are
  observations, not safety proofs.
- Engineering judgement: conjecture-level positions -- the structure-freeness
  hedge ({{hedge}}). Sound as reasoning under uncertainty, explicitly not
  theorems.

## Twist security {#twist}

Protocols that process x-only inputs without full point validation can be
attacked via the quadratic twist. The acceptance predicate requires a
PRIME-order twist (cofactor 1, L bits; for ck521r1 521 bits): there is no
small subgroup on the twist at all, so
small-subgroup and generic twist discrete-log attacks have no purchase. This
is the strongest form of twist security; a large-prime-factor bound, as the
earlier prototype met it with a 518-bit non-prime twist, is not accepted by
the procedure (see {{curve-status}}).

## Standard ECDLP hardening

n is a proven L-bit prime (cofactor 1; 521 bits for ck521r1), so Pohlig-Hellman offers no
reduction. The curve is non-anomalous (n != p), ruling out the Smart/SSA
additive transfer, and non-supersingular with large embedding degree, ruling
out MOV/Frey-Rueck multiplicative transfer. j(E) is not a class-number-1 CM
invariant, and the endomorphism structure is verified by ideal-order testing
(see {{disc}}).

## On the discriminant and the CM claim {#disc}

Let t = p + 1 - n be the trace of Frobenius and -D = 4p - t^2 the
CM-discriminant-derived value (for ck521r1 a 523-bit integer). For ck521r1, -D
has been fully factored (ECM; see {{reproduction}}, {{cm-cert}}): -D = q1 * q2 with q1
(141-bit) and q2 (382-bit) both proven prime (APR-CL) and distinct. Therefore
-D is squarefree. Because D = t^2 - 4p = 1 (mod 4), the field discriminant is
D_K = D (conductor f = 1), so the Frobenius order Z\[pi\] equals the maximal
order O_K of the imaginary quadratic field K = Q(sqrt(D)). The class-group
ideal-order test of {{criteria}}, applied in Cl(D_K), gives h(O_K) > 10^7.

ck521r1 therefore does make the strong endomorphism statement: the CM field
has class number far above any small-discriminant CM case, and -D is squarefree
and D fundamental -- a proof (Tier 1, {{tiers}}), no longer only the
class-number-1 acceptance predicate. The complete values (p, n, t, -D, its
SHA-256, the factorization, D_K, and the staged proof S0-S4) are recorded in
{{cm-cert}}. Every instance of the procedure carries the same statement at the
predicate level and needs its own certificate for the proof level.

## Rigidity as a hedge against an unknown attack {#hedge}

ck521's structural minimalism is a conscious hedge, and its status is
conjecture, not proof. "No known attack" is not "proven secure": a
structure-free, rigidly generated curve reduces the surface on which a future
attack could gain purchase, without asserting that any specific attack exists.

The motivating observation is factual (a bounded observation, see {{tiers}}): a
2026 AI-assisted result against structured (module) lattices lowered their
margin -- though to a point still astronomically far from practice -- while
unstructured (plain-LWE) constructions saw no successful attack. The mechanism
of that result is not public; it is an unknown method, and we do not know its
reach. If it exploits algebraic structure as such, rather than lattices
specifically, then it is not problem-bound: structured instances across problem
families -- including structured instances of the elliptic-curve discrete-log
problem, such as special-form primes, special curves, or extra endomorphisms /
CM -- could share the exposure, at least at the level of concrete
instantiation.

ck521 therefore removes the structural handle wherever it can, so the curve is
hardened whatever problem such an unknown technique ultimately attacks. This is
motivated by the unknown and possibly structure-general nature of the
mechanism, NOT by a technical transfer from lattices to curves (which would be
unsound: the two rest on different hard problems). We likewise do not know the
mechanism IS structure-general -- hence conjecture, not proof. Against quantum
attack this hedge buys nothing (see {{threat-model}}); it is a classical hedge.

## Structure-freeness made concrete: no special-form prime {#field-structure}

The hedge of {{hedge}} is not only abstract; it has a concrete, nameable
instance in ck521's field prime. The NIST curves use special-form (Solinas /
generalised-Mersenne) primes -- P-521's field is the Mersenne prime 2^521 - 1,
P-256's and P-384's are low-weight sums and differences of powers of two --
chosen for fast modular reduction. That structure is an efficiency feature, not
a security requirement, and no public attack exploits it for the discrete-log
problem.

ck521 nonetheless forgoes it: p is verifiably pseudo-random and explicitly not
of special form ({{generation}}). This is the hedge applied to the field -- a
prime with no exploitable arithmetic structure offers no field-level handle to
an unknown technique, at the cost only of slower reduction. At L = 521 a
ck521 curve is 521-bit like P-521, but without P-521's Mersenne structure: the
same security size with less to grip.

The claim is deliberately modest. No known attack is enabled by a special-form
prime; the point is simply that a structure one does not rely on is a structure
one cannot be surprised by. It is a classical hedge (Shor is indifferent to it)
of the conjecture tier ({{tiers}}), and it composes with the other
structure-free choices rather than standing alone: no special curve class
(anomalous, supersingular, small embedding degree, CM class-number-one are
rejected by {{criteria}}), no ENGINEERED A = -3 isomorphism hook (A is
verifiably pseudo-random; the incidental iso to an A=-3 curve noted in
{{generation}} is a property of a random A, not a chosen relationship), and a
minimal, pre-committed coefficient that leaves no bits to grind
({{predicate-binding}}). Structure-freeness is thus not one argument but a
family of them, each removing a different handle; the field prime is only the
most concrete.

The one place the special structure is not neutral is implementation. Fast
reduction for a Solinas prime ends in a data-dependent conditional ("extra")
subtraction; for P-256 it occurs with probability about 0.11 for a
multiplication and 0.20 for a squaring on random inputs, an input-dependent
branch that is a documented simple-power / EM side channel and, under a unified
add/double, can leak scalar bits {{SakaiSakurai2005}}. The sparse structure also
impedes masking: P-256's prime has a 96-bit run in its binary expansion, so a
randomised modulus is biased unless the masking randomness is longer than that
run {{BelaidRivain2021}}. A verifiably pseudo-random, non-special prime forces
uniform Montgomery or Barrett reduction, with no prime-shape-dependent
conditional step and no masking bias from long runs; the surface is removed by
construction rather than by implementation discipline. This is an
implementation-level attack surface, not an ECDLP attack -- the discrete-log
claim above is unchanged -- but on the constrained and hardware targets ck521 is
aimed at ({{implementation}}), that is exactly the surface that matters.

## Threat model: two clocks {#threat-model}

ck521 is engineered against two timelines that must not be conflated.

The classical clock is the acute one. Here structure-freeness, rigidity and a
521-bit field hedge against classical cryptanalysis and against the unknown,
possibly structure-general attack of {{hedge}}. This is where the curve does
its real work, and where the pressure to buy field-migration time is immediate.

The quantum clock is separate and longer-horizon. Shor's algorithm solves the
discrete log regardless of the curve's structure, so structure-freeness does
not help here. Key length does, but only as headroom, not immunity: a 521-bit
instance costs roughly twice the logical qubits of a 256-bit one and a deeper
circuit, hence a larger machine that arrives later on the scaling curve. The
curve is not post-quantum; post-quantum resistance lives in the hybrid / PQC
layer, with ck521 as the classical anchor.

Two properties bound the quantum exposure further:

- Shor is per-instance: it yields no reusable classical shortcut over all keys.
  Each target needs its own full quantum computation (state preparation,
  instance-specific entanglement, error correction across the circuit depth,
  readout). Perfect forward secrecy therefore turns "break once, read
  everything" into "one full quantum run per session".
- Harvest-now-decrypt-later bounds, but does not remove, the benefit of forward
  secrecy, and its own severity is bounded and data-dependent (see {{hndl}}).

On all public evidence a quantum computer capable of a 256- or 521-bit ECDLP is
far off: the gap between today's hundreds-to-low-thousands of noisy physical
qubits and the millions of physical qubits with long coherent runtime such a
computation needs is large, and the scaling is the hard part. This document
takes no position on when, or whether, that gap closes; the one asymmetry that
compels hedging regardless is harvest-now-decrypt-later.

## Harvest-now-decrypt-later, calibrated {#hndl}

Harvest-now-decrypt-later (HNDL) -- record ciphertext today, decrypt once a
quantum computer exists -- is real, and has long been the right argument for
starting migration early. It is also increasingly over-escalated; its severity
is bounded and should be assessed, not asserted.

The decision criterion is Mosca's inequality: migrate before X + Y > Z, where X
is how long the data must stay secret, Y is the migration time, and Z is the
time until a quantum computer can decrypt it. For data with a short secrecy
lifetime (session content, short-lived tokens) HNDL is moot -- by the time Z
arrives the data is worthless. It is a genuine threat only for long-secrecy
data: state secrets, health records, long-lived identity and root keys.

Throughput, not a batch job. Even after a capable machine exists it does not
decrypt an archive wholesale. Shor is per-instance (see {{threat-model}}): each
harvested key needs its own full run -- instance setup, circuit execution
(hours in the published estimates), readout, retries -- on machines that will
at first be singular, enormously expensive, contended and slow. Realistic early
throughput is a handful of keys per day on one machine; more throughput means
building more full-scale machines, linear in hardware that does not exist. The
adversary therefore triages scarce runs onto the highest-value targets, not the
bulk capture.

Where HNDL actually bites is governed less by the curve than by key reuse: a
static long-lived key without forward secrecy means one run unlocks years of
traffic. With PFS and ordinary data lifetimes the exposure is modest -- one run
per session, triaged, on a machine that does not yet exist. For signatures the
exposure differs again: a future break does not retroactively forge a
past-authenticated session, so the risk sits in long-lived signing keys,
mitigated by rotation and hybridisation. A 521-bit field pushes Z out (a larger
machine) and raises the per-run cost, but the dominant levers are time-to-Z,
PFS, and the data's secrecy lifetime -- not the curve alone.

## Realistic appraisal of the quantum timeline {#appraisal}

Two things keep the quantum clock honest.

First, the headline estimates for breaking public-key cryptography have indeed
fallen fast -- for RSA-2048, from 20 million noisy qubits (Gidney & Ekera 2019,
arXiv:1905.09749) to under one million (Gidney 2025, arXiv:2505.15917); ECC-256
is quantum-easier than RSA (roughly 3x fewer logical qubits) and is expected to
be the first widely deployed scheme compromised, with a 2026 estimate (Babbush
et al., Google; ePrint 2026/625) putting secp256k1 at under half a million
physical qubits in minutes on an assumed superconducting device. But almost all of that
reduction is algorithmic and systems-engineering progress on paper; it
describes a machine that does not exist. The hardware reality is
below-threshold error correction demonstrated at about 100 physical qubits
(Google Willow, 2024), against a requirement of millions of physical qubits,
logical error rates near 1e-9, billions of error-free operations, and the
set/readout and cryogenic control that must scale with them. The estimates
shrink; the machine does not (yet).

Second, blanket "factor-N speedup" claims are unsound. An exponential quantum
advantage requires rare algebraic structure (Shor); absent it the advantage is
at best quadratic (Grover) and often not practical. A "factor ~10" figure in
circulation is most likely a quantum-error-correction lambda (logical error
falling about 10x per code scale-up, as reported by Quantinuum) -- an
error-suppression metric, not a computational speedup. Quantum computers were
never expected to accelerate every workload; the business case is a narrow
class of structured problems.

Classical cryptanalysis deserves the same sobriety: a result is read by its
actual security-bit delta, and most headline "breaks" shave a bit or two rather
than collapsing a scheme. P-256 is not classically broken; what is genuinely
unknown -- and must not be guessed -- is the precise margin of any curve
against a hypothetical structural attack of the kind {{hedge}} posits. That
unknown is an argument for conservatism, not for alarm.

## Design philosophy: structure-freeness vs. anti-grinding {#design-philosophy}

ck521 pursues one goal -- structure-freeness -- for every parameter, and
applies per parameter the mechanism that reaches it with the least residual
freedom (see {{thesis}}). Minimality and structure-freeness are complementary
here, not opposed:

- p and A are verifiably pseudo-random, both pi-derived from one common seed
  (differing only by hash label). Neither uses a minimal choice, because that
  would reintroduce structure (a special-form prime for p; special j-invariants
  or the A = -3 hook for A).
- B is minimal: this is both structure-free (the acceptance predicate
  excludes the structured cases) and the strongest anti-grinding posture,
  since a minimal value has no free bits to search.

### The binding condition {#predicate-binding}

The anti-grinding guarantee of a minimal coefficient is conditional. "The
smallest B satisfying predicate P" removes designer freedom ONLY IF P is:

- complete: every acceptance criterion is listed ({{criteria}}), with none
  held in reserve; and
- pre-committed: P is published and fixed BEFORE the search, so the criteria
  set cannot itself be tuned to steer the outcome.

If P could be adjusted after the fact, the predicate would become the
grinding knob that the minimal-B choice was meant to remove. Implementers and
reviewers MUST therefore treat {{criteria}} as frozen; any change to the
predicate yields a different curve that requires its own review.

### The prime twist as a criterion {#prime-twist}

A prime-order twist (cofactor 1) is the twist-security ideal: with no small
subgroup on the twist, small-subgroup and generic twist attacks have nothing to
act on. The procedure makes it a criterion of the predicate ({{criteria}}),
with no weaker alternative, so that every instance is in one class and the
verifier has one check. For the prototype it had been an aspiration the
predicate did not require, because a bounded scan had not found one
({{scan-log}}); the run that produced ck521r1 met it at search index 49117,
the first index satisfying the whole predicate, and the first-hit rule leaves
no room for a search beyond that. This is the one point where the instance strictly
improves on the prototype.

# Implementation considerations {#implementation}

Because p is verifiably pseudo-random and not a special-form prime
({{field-structure}}), field reduction uses generic Montgomery arithmetic (for
example CIOS); there is no Solinas/Mersenne fast-reduction path. This is the
deliberate cost of the field-structure hedge -- slower reduction, not larger
keys. Two properties keep p implementation-friendly:

- p = 3 (mod 4): square roots are a^((p+1)/4) mod p (no Tonelli-Shanks);
  inversion is a^(p-2), or a constant-time extended-GCD variant.
- The modulus leaves spare high bits in the top machine word in both the 64-bit
  representation (9 limbs, R = 2^576; 55 spare bits) and the 32-bit one
  (17 limbs, R = 2^544; 23 spare bits), so both the "no final subtraction" and
  the "noCarry" Montgomery optimisations apply.

The Montgomery constants (-p^-1 mod 2^w and R^2 mod p) derive directly from p;
their concrete values for both word widths are given in {{field-arith}} as a
verification anchor. Typical hardware mappings: x86-64 CIOS with MULX + ADCX/ADOX; ARM64 with
MUL/UMULH; ARMv7 with UMAAL; portable fallbacks via 128-bit integer types
(C/Rust) or math/bits (Go).

# IANA Considerations

This document has no IANA actions. The object identifier of the instance
ck521r1 is 1.3.6.1.4.1.35142.16.1, assigned under VX4.NET's private enterprise
arc (see {{parameters}}) and out of scope for IANA.

# Security Considerations Summary

ck521 produces conservative, rigid, structure-free L-bit curves (521 for the
instance) with a prime-order quadratic twist (cofactor 1), proven prime order
and cofactor 1;
ck521r1 is one such curve, fully verified. The assurance rests on the
structural properties of {{criteria}}, which every conforming run must meet,
on the pre-commitment condition of {{predicate-binding}}, and on independent
verification of each instance ({{verification}}); not on the absence of a
currently known attack.

--- back

# The Instance ck521r1 {#instance}

This appendix gives one curve produced by the procedure of {{generation}} with
L = 521 and tag ck521r1-20261210T2300Z, in full: identity, domain parameters,
the CM discriminant certificate, the optional A = -3 isomorphism, functional
test vectors, implementation status, the prototype's scan log and the
Montgomery constants. Nothing in it is normative for the procedure; another
run yields another instance with its own appendix of this form.

## Curve status and identity {#curve-status}

The instance specified here is the final ck521r1 (tag ck521r1-20261210T2300Z): p and A
are derived from one common pi-seed, differing only by hash label, and B is
minimal, under a contract rule that uses a single common seed for every
parameter. All domain parameters, indices, test vectors and the base point
below are the final curve's.

An earlier ck521r1 PROTOTYPE (tag ck521r1-20261207T0010Z) used a string-seed
override for the field prime (--pseed "CK521-p") and a twist whose largest
prime factor was 518 bits (not itself prime). It is a valid curve but is
superseded by the final curve specified here; it is referenced only where the
scan log ({{scan-log}}) records its bounded search. The two derivations are
cryptographically equivalent in kind; the final curve is preferred because it
uses the single common seed and attains a prime-order twist.

## Domain parameters {#parameters}

The domain parameters of ck521r1 (tag ck521r1-20261210T2300Z), as produced by
the procedure of {{generation}}. All values hexadecimal, big-endian.

~~~
p  = 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b96
     8f1
       663185e6b00df6f5a98098cbac3914837da0c01e36e9ed9561123b0110dfe2
       7093
     (521 bit, p = 3 mod 4; verifiably pseudo-random, no special form)

A  = 0x96628fa68412b8610f4c7abcf6e4fa049954b0cf0356517000a6868e192c19
     33c
       4d25c96a4b5189faa81b4fc7ef094c2aa575b8e8003d44e8ab14124aa70874
       07d
     (A = H("A", 49117) mod p;
      incidentally F_p-isomorphic to an A = -3 curve)

B  = 0xbfde   (= 49118, minimal; B-search index i = 49117)

G  = (X, Y), compressed prefix 0x02 (Y even):
X  = 0x1
Y  = 0x797ceca85e629ff0f9c0227cdbe57430f3de75319832d9331da153c839bead
     c7d
       4fa973dce277c697915946b3834d38dfa869501ef8bc66ff8ea9a75fff5a3f
       32c

n  = 0x1f30b67b58c9bdac31493802560ef38c4a5126661bf39f1817d87abec58b96
     8f1
       799fbcfba6f875188f90ebcf900baf86a700cf649a6de1e27b2f5741b55f35
       410f
     (521 bit, prime, n = 3 mod 4)

h  = 1
~~~

Quadratic twist E': #E' is PRIME (cofactor 1, 521 bit). The final ck521r1 thus
has both a prime-order group E and a prime-order twist E' -- the twist-security
ideal (see {{twist}}, {{prime-twist}}), not merely a large-prime-factor twist.

The curve's formal short name is ck521r1 (lower-case, following the Brainpool
convention, e.g. brainpoolP512r1). Its object identifier is
1.3.6.1.4.1.35142.16.1 (DER: 06 0A 2B 06 01 04 01 82 92 46 10 01): arc 16
(0x10) under VX4.NET's private enterprise number 35142 holds the ck521 curves,
leaf 1 is ck521r1.

## CM discriminant certificate of ck521r1 {#cm-cert}

This records, in full, the values behind the CM claim of {{disc}} for the
instance ck521r1 and the verification step 6 of {{verification}}. Every other
run of the procedure needs its own certificate of the same form. All integers are exact; a reviewer
reproduces them with `cm_disc.py` / `cm_ecm.py` / `cm_verify.py`
({{reproduction}}) from the published p and n.

Definitions: t = p + 1 - n (trace of Frobenius, negative); -D = 4p - t^2 > 0
(so D = t^2 - 4p < 0 is the Frobenius discriminant); q1, q2 the prime factors
of -D; D_K the fundamental field discriminant; h(O_K) the class number of the
maximal order.

~~~
t   = -22499014301334986085613997660884576796429482791374901202619173
       64024008242286715

-D  = 4p - t^2   (523-bit, 158 decimal digits, -D = 3 (mod 8))
    = 217023175199979183644979601253750550858358020489589449138197546
      610079970998761846921829012568954484459258316412480845306268688
      79850548188760159095063787710259

SHA-256(decimal -D) =
    87d1707a692a04380847ec5450f38888f65a3d5129053c899279fed705a6ac6a

-D  = q1 * q2   (ECM, fully factored; q1 != q2 -> -D squarefree)

q1  = 2608230203984878537154340490371394864758449
      (43 digits, 141-bit, prime -- APR-CL)

q2  = 832070631144479285994654371574199107596286937436654217419939341
      6149599306363122460011055157360833393118791349478691
      (115 digits, 382-bit, prime -- APR-CL)

D = 1 (mod 4)  ->  D_K = D, conductor f = 1
               ->  Z[pi] = O_K (maximal order)
h(O_K) > 10^7  (ideal-order test in Cl(D_K):
                a test ideal of order > 10^7)
~~~

Staged proof (each stage independently re-checkable; `cm_disc.py`, then
`cm_ecm.py` for the factorization, closed by `cm_verify.py`):

- S0: form and SHA-256 gate -- -D equals 4p - t^2 from the published p, n and
  matches the digest above.
- S1: bounded trial division (to 2^32) finds no factor, so |D_K| > 2^32;
  by Watkins {{Watkins2004}} this already gives h(O_K) > 100.
- S2: ideal-order test in the class group (test prime l = 5) exhibits an ideal
  of order > 10^7, so h(Z\[pi\]) > 10^7.
- S3: ECM (GMP-ECM, staged B1) factors -D completely into q1 and q2; q1 is
  found at the t45 level.
- S4: with -D fully factored, D_K is known exactly; -D squarefree and
  D = 1 (mod 4) make D_K = D fundamental with conductor 1, hence Z\[pi\] = O_K,
  and
  the ideal-order test in Cl(D_K) confirms h(O_K) > 10^7 -- the proof.

The claim level is Tier 1 ({{tiers}}): a proof, resting only on the published
p and n, the exhibited factorization (checkable by one multiplication), APR-CL
primality of q1 and q2, and the ideal-order computation.

## Optional fast doubling via the incidental A = -3 isomorphism {#iso-neg3}

Many secure-element accelerators -- and the NIST prime curves, which all fix
A = -3 -- exploit the A = -3 point-doubling shortcut: in Jacobian coordinates
the doubling term 3\*X^2 + A\*Z^4 collapses to 3\*(X - Z^2)\*(X + Z^2), saving work
per doubling. ck521r1 does NOT set A = -3 (A is verifiably pseudo-random; see
{{thesis}}), but A/(-3) is a quadratic residue mod p, so the curve is
F_p-isomorphic to a curve with coefficient -3: because p = 3 (mod 4) a quadratic
residue is also a fourth power, so there is u with u^4 = -3/A, and the map
(x, y) -> (u^2\*x, u^3\*y) carries E onto y^2 = x^3 - 3\*x + B'' with B'' = B\*u^6
(so A'' = A\*u^4 = -3). (Numerically verified for ck521r1.)

An implementation MAY therefore run its inner doubling on the A = -3 model --
transform the input point once, compute with the A = -3 shortcut, transform the
result back -- to obtain the accelerator's fast-doubling path. This is an
OPTIONAL efficiency choice and a private implementation detail: it changes
nothing on the wire and nothing about the specified curve. The domain
parameters, encodings and test vectors remain those of ck521r1 with A as given
in {{parameters}}; implementations that do not use the transform compute with
the generic A directly. The security posture is unaffected -- A remains
verifiably pseudo-random and is not selected for this relationship (see
{{field-structure}}); the isomorphism is an available benefit of a random A,
not a chosen hook.

Two independent reference implementations (C and Go, CIOS Montgomery) reproduce
the base point G from (p, A, B); ECDH (shared-secret agreement) and ECDSA (valid
signature plus negative cases) pass. The reproducible vectors are in
{{test-vectors}}.

## Functional Test Vectors {#test-vectors}

The following vectors are informative and belong to the final ck521r1. They
were produced by the reference tool `curvetests.py` with label "minimal-b".
Scalars are derived deterministically: scalar = (SHA-512("CK-KAT/" || role ||
"/" || label) mod (n - 1)) + 1, hash output read big-endian, with role "d"
and "k" (ECDSA) and "ecdh-a" and "ecdh-b" (the two ECDH private scalars), so
the vectors are reproducible across implementations; the ECDSA
{{FIPS186-5}} nonce is therefore deterministic but is NOT RFC 6979 {{RFC6979}}. These vectors
check group operation, not nonce-generation conformance.

Message (UTF-8): "ck521 functional test vector"
Signature hash: SHA-512.

~~~
ECDSA:
  d  = 0x268c62f077d3cbd0ed5dd743bc9ce249200a5ad754bcec1a881a34acbea4
       a846
         09d62ca0c01f14fbad4c103d2da5002f4cdf2cebdf65dfcc8c1a75e2f553
         f8a3
  Qx = 0x4ba015418949659cc96ad4cd7ecea25197ae2b60febb0280fda4c4cb429d
       510f
         3343e41cc32c66edc9ba6e41c08f8a0ba952b2c85d154296c55428433667
         ed1057
  Qy = 0x18845e5df8ebcd874f1b4244500db06e3a3e310d0bad98ae9bc56fa14a5c
       4bd59
         3cd92fc9e51a1590baed3847578064d3fff1f31dd4dd30f31b2a84133bd6
         8de2a2
  k  = 0xfe6d55795b7c30b06e1991f8b84c2d0a2fb668b05429491c2ba4eec0ec2b
       51e3
         1d2481c7b69a5ccc7f3e7f6e24f112a0e08149fead570cf240b00f90b6c9
         cc5e
  r  = 0x7a8a25d52c8f8f37bc7b3a727ee95b15d1a63fda2788dd3846498ff029c8
       67ab
         e524067e9f8dd846182d4f1efb2ce1b67d92d0a84c5e183c0554e5130070
         967a2a
  s  = 0x4440f4377606b0eb30bc1ec1fbd522479fae821e67cf42289a106578818e
       90be
         8b562e384c456c559eebe7bf96852185cdc52d4a2864b9981b05f1c27711
         6a50aa

ECDH (shared x-coordinate):
  x  = 0x1bad41ed84bdabdeb50f1c8a8289373b224e65ac7d52ad774e6cb8448b2e
       6641
         99c1679e7718fc85545f78a83741d168ee9925ddc9d4ca3a05a71091f5db
         2475eab
~~~

Negative vectors that isolate the coordinate range check. A point whose
coordinates are reduced modulo p instead of being rejected can land on the
curve, so a missing range check x, y < p is not caught by the curve-equation
test alone. The two inputs below reduce to the base point G = (1, G_y) and
MUST be rejected by ECDH and by ECDSA verification; G itself is the control
and is accepted:

~~~
  (p + 1, G_y)      x out of range, reduces to G
  (1, p + G_y)      y out of range, reduces to G
~~~

The reference KAT program checks both against ECDH and ECDSA verification,
together with the eight negative ECDSA cases (altered e, r, s and public
point; r and s equal to 0 and to n).

## Implementation status {#impl-status}

Beyond the C and Go reference implementations, ck521r1 has been exercised on a
range of commercial secure elements using only native card primitives through
the standard APIs, with no software big-integer arithmetic in the applet and no
change to any card operating system -- the deployment condition of
{{why-weierstrass}}.

On Java Card it was supplied as explicit domain parameters and exercised with
on-card key generation, ECDH, ECDSA under SHA-256/384/512, and the
{{test-vectors}} reproduced on the card. Point decompression is not offered by
the Java Card EC APIs; where a card performs it through the RSA engine (a
modular exponentiation with modulus p padded in front to the key length, the
shortest usable modulus being 528-bit since p is 66 bytes), the Note names the
RSA key used.

| Platform | Result | Note |
|---|---|---|
| NXP P71 D321 | pass | private key, 528-bit |
| NXP P60 | pass | |
| Galaxy Watch 4, NXP SN220 | pass | public key, 528-bit |
| Galaxy S23, NXP SN220 | pass | public key |
| Galaxy Watch 6, NXP eSE | pass | public key |
| Galaxy Watch Ultra 7, NXP SN220 | pass | public key |
| Galaxy S24, Samsung eSE | pass | DH_PLAIN_XY returns x \|\| y without leading 0x04 |
| Galaxy Tab Active 3, Samsung eSE | pass | |
| IDEMIA ID-One Cosmo v9.2, Infineon SLC52 | pass | |
| THOTH T101, TMC THD89 | pass | |
| Thales eUICC | pass | |
| Thales eUICC, STMicro ST33 | pass | DH_PLAIN_XY returns x only |
| Lenovo pluggable eSIM, Thales eUICC | pass | |
| G+D eUICC, Infineon | pass | DH_PLAIN_XY not available; private key, 528-bit |
| G+D eUICC test sample, Infineon | pass | private key, 528-bit |
| NFC ring, Infineon | pass | DH_PLAIN_XY not available; one short-form DER length |
| NXP SE051P2 | pass | private key, 528-bit |
| Infineon SLJ52GCA150 | not supported | no 521-bit EC keys (NO_SUCH_ALGORITHM) |
| ZeitControl BasicCard ZC7.6 D, NXP P5CD081 | pass | ck521r1 as a custom EC-p curve (not Java Card) |

Seventeen of the eighteen Java Card platforms run ck521r1; the Infineon
SLJ52GCA150 exposes no 521-bit prime-field EC. On the platforms that ran it,
ECDH rejected invalid inputs -- points off the curve, a coordinate x >= p, the
all-zero point, and wrong-length input. The deviations noted are confined to
optional features (the ALG_EC_SVDP_DH_PLAIN_XY output format and one short-form
DER length) and are observed behaviour of the specific cards tested, not
properties of the vendors' other products.

Taken together, this shows ck521r1 is implementable on a broad set of commercial
secure elements using native short-Weierstrass primitives, consistent with the
deployment class of {{thesis}}.

## Scan log / null result (prototype) {#scan-log}

This appendix records the earlier PROTOTYPE's bounded search; it is historical
context, not a property of the final ck521r1 (which has a prime twist). For the
prototype, a bounded search for a superior curve or a prime twist was run over
the index window 172705 .. 360372, covering (and slightly exceeding) the
pre-committed bound of twice the first-hit index (345410). Qualifying hits
observed:

~~~
  i        twistRem   twist_prime   note
  172705   518 bit    no            selected (prototype, minimal B)
  194647   509 bit    no            inferior
  203904   516 bit    no            inferior
  222833   515 bit    no            inferior
  299275   508 bit    no            inferior
  360372   516 bit    no            inferior
~~~

No prime twist was observed in the prototype's window, and no curve with a
twist larger than 518 bit. This is a bounded empirical null result over that
scanned window. The later generic common-seed run (a different parameter set,
tag ck521r1-20261210T2300Z) DID obtain a prime twist within the first few
qualifying candidates; that curve is the final ck521r1 ({{curve-status}},
{{prime-twist}}). The prototype scan therefore records only that prime twists
were not found in that particular window -- not that they are rare.

## Montgomery constants for verification {#field-arith}

Field reduction uses generic Montgomery arithmetic ({{implementation}}). The
constants below derive directly from the field prime p ({{parameters}}) and are
given here as a verification anchor: any conforming Montgomery implementation
(for example fiat-crypto word_by_word_montgomery, gnark-crypto, crypto-bigint)
reproduces them for its word width. The quantity m' (= -p^-1 mod 2^w) is the
fastest single check; R is the Montgomery form of 1 and R^2 is the
to-Montgomery conversion constant. These values were computed independently;
p = 3 (mod 8).

64-bit limbs (9 limbs, R = 2^576):

~~~
m'  = -p^-1 mod 2^64 = 0x019b3c14b70bd265
R   = 2^576  mod p   = 0x855c255d96357d5d411b632db7d48f8846b59c038b32
                       66e6a869ccf72c2c7bc24b3f589882f1b052896e565363
                       5ed70fe3aa2cb2094812ff675c3a350d782038b2
R^2 = 2^1152 mod p   = 0x1b337a1786acfc7a1afc695a9e347df1ce35fd17b7fe
                       6df8538a3fc7f7ae6de4b0d072ba706549f586e66ae9bb
                       f679068d23706e1342a7e74e9e0d91b7adabfec89
~~~

32-bit limbs (17 limbs, R = 2^544):

~~~
m'  = -p^-1 mod 2^32 = 0xb70bd265
R   = 2^544  mod p   = 0xfb37373aa96300dc5ab9536c32766696ced30c6c6073
                       065d39d561e84c48dfbbf4ca0d77ddcda5d8bc6ef8c881
                       cad027caff24679949da36bf4e6150137094473c
R^2 = 2^1088 mod p   = 0x13a4cce4831cef30fd580cd8f9d6fefe7032a2c1ffd5
                       454026dd6b278de4f03eff7563120a543606737f765ae4
                       e2bc5e3dc3344ae9ea6cb52d1e235c204b0e4e175
~~~

The 32-bit m' is the low word of the 64-bit m'. Verification invariant:
p * m' = -1 (mod 2^w). Limb layout: 9 x 64 and 17 x 32 respectively.

# Reproduction scripts {#reproduction}

- `curvegen521.py` -- generation (seed, p, A, minimal-B search, criteria,
  per-hit verification).
- `verify521.py`   -- structural verification ({{criteria}}, {{verification}}).
- `order_proof.py` -- proof of #E = n without a point count and check of the
                      ECPP certificates for p, n and #E'; Python standard
                      library only ({{order-proof}}).
- `ecpp_cert.py`   -- generation of the ECPP certificates with PARI
                      `primecert` ({{order-proof}}).
- `cm_disc.py`     -- staged CM-discriminant proof S0-S2/S4 ({{cm-cert}}).
- `cm_ecm.py`      -- ECM factorization campaign for -D, stage S3 ({{cm-cert}}).
- `cm_verify.py`   -- independent re-check of the CM certificate ({{cm-cert}}).
- `curvetests.py`  -- functional ECDH/ECDSA tests and KAT vectors
                      ({{test-vectors}}).

Frozen reference versions (SHA-256 of the reference files that reproduce the
parameters and vectors in this document):

~~~
curvegen521.py
    cf92b2a641befa062e9a5358681175ec9ba1f736042e35b8ea3fce904a6ad485
verify521.py
    e407327e2ac1b7dae3bd48656d732b132a1eb04840a211e9fd0c53338466f6fe
cm_disc.py
    098c058b3ee9825b4bf2f98457447272799fcfde8262b8d536448a714739d8e8
cm_ecm.py
    f2cf62cdd96d9ac812ad7aa8036231f70a0ee972f9243141c79b0eada69bd80d
cm_verify.py
    af4dc045be8a9e1b6f2d09aa52a8740c1ad21208bb3069313592edb8645fee3e
curvetests.py
    2bdaccebf3e3b9e76aea3cab29402d51dc5b1f9db94cec1debeee78ef5ad6d04
order_proof.py
    ac1976e5b48be7af6064e741fda92eafdc10d0796ba17d53756e0fb07887a5c3
ecpp_cert.py
    1f747e22365ed57ee854f759aadbe97040b628b9a1e49703aadaf8f5e31ae0f2
params/ck521r1-ecpp.json
    9021257e018db2a6554bbb11d1c5be163d565272c724354802e50bb4ba832a75
~~~

A reviewer confirms the reference tools by re-computing these digests over the
published files. Any change to a script yields a different digest and requires
re-freezing.

# Acknowledgements

The author thanks the friends and colleagues who gave support and feedback
during this work. They are not named individually at this stage.

The derivation and the verification tooling ({{reproduction}}) were developed
with the help of an AI assistant; all domain parameters and security-relevant
claims in this document were independently re-computed and checked by the
author.
