// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Christian Kahlo / VX4.NET
package main

import (
	"fmt"
	"math/bits"
)

const N = 9

// Finale Kurve ck521r1-20261210T2300Z — F_p, CIOS-Montgomery (9x64).
var Q = [N]uint64{0x123b0110dfe27093, 0xa0c01e36e9ed9561, 0x8098cbac3914837d, 0x3185e6b00df6f5a9, 0x87abec58b968f166, 0x126661bf39f1817d, 0x93802560ef38c4a5, 0x0b67b58c9bdac314, 0x00000000000001f3}

const QINV uint64 = 0x019b3c14b70bd265 // -p^-1 mod 2^64

var R2 = [N]uint64{0xe0d91b7adabfec89, 0x3706e1342a7e74e9, 0x66ae9bbf679068d2, 0x072ba706549f586e, 0xa3fc7f7ae6de4b0d, 0x5fd17b7fe6df8538, 0xc695a9e347df1ce3, 0x37a1786acfc7a1af, 0x00000000000001b3}
var ONEm = [N]uint64{0x5c3a350d782038b2, 0xaa2cb2094812ff67, 0x6e5653635ed70fe3, 0x3f589882f1b05289, 0x69ccf72c2c7bc24b, 0xb59c038b3266e6a8, 0x1b632db7d48f8846, 0x5c255d96357d5d41, 0x0000000000000085}
var ONEn = [N]uint64{1}
var Ac = [N]uint64{0xb14124aa7087407d, 0x575b8e8003d44e8a, 0x81b4fc7ef094c2aa, 0xd25c96a4b5189faa, 0xa6868e192c1933c4, 0x54b0cf0356517000, 0x4c7abcf6e4fa0499, 0x628fa68412b8610f, 0x0000000000000096}
var Bc = [N]uint64{0xbfde}
var GYc = [N]uint64{0xea9a75fff5a3f32c, 0x869501ef8bc66ff8, 0x15946b3834d38dfa, 0xfa973dce277c6979, 0xa153c839beadc7d4, 0xde75319832d9331d, 0xc0227cdbe57430f3, 0x7ceca85e629ff0f9, 0x0000000000000079}

// EXP_INV = p-2, EXP_SQRT = (p+1)/4
var EXPinv = [N]uint64{0x123b0110dfe27091, 0xa0c01e36e9ed9561, 0x8098cbac3914837d, 0x3185e6b00df6f5a9, 0x87abec58b968f166, 0x126661bf39f1817d, 0x93802560ef38c4a5, 0x0b67b58c9bdac314, 0x00000000000001f3}
var EXPsqrt = [N]uint64{0x448ec04437f89c25, 0x6830078dba7b6558, 0x602632eb0e4520df, 0x8c6179ac037dbd6a, 0x61eafb162e5a3c59, 0x4499986fce7c605f, 0x24e009583bce3129, 0xc2d9ed6326f6b0c5, 0x000000000000007c}

func geq(a, b *[N]uint64) bool {
	for i := N - 1; i >= 0; i-- {
		if a[i] != b[i] {
			return a[i] > b[i]
		}
	}
	return true
}
func csub(a *[N]uint64) {
	if geq(a, &Q) {
		var br uint64
		for i := 0; i < N; i++ {
			a[i], br = bits.Sub64(a[i], Q[i], br)
		}
	}
}
func fadd(a, b *[N]uint64) [N]uint64 {
	var r [N]uint64
	var c uint64
	for i := 0; i < N; i++ {
		r[i], c = bits.Add64(a[i], b[i], c)
	}
	csub(&r)
	return r
}
func fsub(a, b *[N]uint64) [N]uint64 {
	var r [N]uint64
	var br uint64
	for i := 0; i < N; i++ {
		r[i], br = bits.Sub64(a[i], b[i], br)
	}
	if br != 0 {
		var c uint64
		for i := 0; i < N; i++ {
			r[i], c = bits.Add64(r[i], Q[i], c)
		}
	}
	return r
}
func mmul(a, b *[N]uint64) [N]uint64 {
	var T [2*N + 2]uint64
	for i := 0; i < N; i++ {
		var c uint64
		for j := 0; j < N; j++ {
			hi, lo := bits.Mul64(a[i], b[j])
			var cc uint64
			lo, cc = bits.Add64(lo, T[i+j], 0)
			hi += cc
			lo, cc = bits.Add64(lo, c, 0)
			hi += cc
			T[i+j] = lo
			c = hi
		}
		s, cc := bits.Add64(T[i+N], c, 0)
		T[i+N] = s
		T[i+N+1] += cc
	}
	for i := 0; i < N; i++ {
		m := T[i] * QINV
		var c uint64
		for j := 0; j < N; j++ {
			hi, lo := bits.Mul64(m, Q[j])
			var cc uint64
			lo, cc = bits.Add64(lo, T[i+j], 0)
			hi += cc
			lo, cc = bits.Add64(lo, c, 0)
			hi += cc
			T[i+j] = lo
			c = hi
		}
		k := i + N
		for c != 0 {
			s, cc := bits.Add64(T[k], c, 0)
			T[k] = s
			c = cc
			k++
		}
	}
	var r [N]uint64
	copy(r[:], T[N:2*N])
	csub(&r)
	return r
}
func toM(a *[N]uint64) [N]uint64 { return mmul(a, &R2) }
func frM(a *[N]uint64) [N]uint64 { return mmul(a, &ONEn) }
func powm(base *[N]uint64, e *[N]uint64) [N]uint64 {
	t := ONEm
	for b := 520; b >= 0; b-- {
		t = mmul(&t, &t)
		if (e[b>>6]>>(uint(b)&63))&1 == 1 {
			t = mmul(&t, base)
		}
	}
	return t
}
func eq(a, b *[N]uint64) bool {
	for i := 0; i < N; i++ {
		if a[i] != b[i] {
			return false
		}
	}
	return true
}

func main() {
	ok := true
	chk := func(name string, c bool) {
		ok = ok && c
		s := "OK"
		if !c {
			s = "FAIL"
		}
		fmt.Printf("%-28s %s\n", name+":", s)
	}
	x := [N]uint64{0xdeadbeef12345678, 7}
	xm := toM(&x)
	xb := frM(&xm)
	chk("toM/frM round-trip", eq(&xb, &x))
	a7 := [N]uint64{7}
	a11 := [N]uint64{11}
	e77 := [N]uint64{77}
	m7, m11 := toM(&a7), toM(&a11)
	pr := mmul(&m7, &m11)
	prn := frM(&pr)
	chk("montmul 7*11==77", eq(&prn, &e77))
	one := [N]uint64{1}
	qm1 := fsub(&Q, &one)
	qm1m := toM(&qm1)
	sq := mmul(&qm1m, &qm1m)
	sqn := frM(&sq)
	chk("(p-1)^2 == 1", eq(&sqn, &one))
	am := toM(&a7)
	ainv := powm(&am, &EXPinv)
	ck := mmul(&am, &ainv)
	chk("a*a^(p-2)==1", eq(&ck, &ONEm))
	Am := toM(&Ac)
	Bm := toM(&Bc)
	t1 := fadd(&ONEm, &Am)
	rhs := fadd(&t1, &Bm)
	y := powm(&rhs, &EXPsqrt)
	y2 := mmul(&y, &y)
	chk("y^2==1+A+B (on curve)", eq(&y2, &rhs))
	yn := frM(&y)
	neg := fsub(&Q, &yn)
	cy := yn
	if yn[0]&1 == 1 {
		cy = neg
	}
	chk("canonical even y == Gy", eq(&cy, &GYc))
	if ok {
		fmt.Println("\nALL CHECKS PASSED")
	} else {
		fmt.Println("\nFAILURE")
	}
}
