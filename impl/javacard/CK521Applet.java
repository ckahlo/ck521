// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Christian Kahlo / VX4.NET
package net.vx4.ck521;

import javacard.framework.APDU;
import javacard.framework.Applet;
import javacard.framework.ISO7816;
import javacard.framework.ISOException;
import javacard.security.ECPublicKey;
import javacard.security.ECPrivateKey;
import javacard.security.KeyBuilder;
import javacard.security.KeyPair;

/**
 * Minimal demonstrator applet for ck521r1.
 *
 * At install time it builds a 521-bit EC key pair whose domain parameters are
 * the explicit ck521r1 parameters (CK521R1) and generates a key pair. This
 * proves the Secure Element accepts the curve via explicit ALG_EC_FP 521-bit
 * parameters -- it is NOT a production key-management applet.
 *
 * APDU:
 *   CLA=0x80 INS=0x01 (GET PUBLIC W): returns the uncompressed public point
 *   W = 0x04 || X || Y.
 *
 * Target Secure Elements: NXP P71 (primary), SN220 (fallback) -- the fully
 * programmable targets that allow explicit 521-bit EC domain parameters.
 */
public final class CK521Applet extends Applet {

    private static final byte INS_GET_W = (byte) 0x01;

    private final KeyPair kp;

    private CK521Applet() {
        ECPrivateKey priv = (ECPrivateKey) KeyBuilder.buildKey(
            KeyBuilder.TYPE_EC_FP_PRIVATE, KeyBuilder.LENGTH_EC_FP_521, false);
        ECPublicKey pub = (ECPublicKey) KeyBuilder.buildKey(
            KeyBuilder.TYPE_EC_FP_PUBLIC, KeyBuilder.LENGTH_EC_FP_521, false);
        CK521R1.applyTo(priv);
        CK521R1.applyTo(pub);
        kp = new KeyPair(pub, priv);
        kp.genKeyPair();
    }

    public static void install(byte[] bArray, short bOffset, byte bLength) {
        // instance AID taken from the install parameters
        new CK521Applet().register(bArray, (short) (bOffset + 1), bArray[bOffset]);
    }

    public void process(APDU apdu) {
        if (selectingApplet()) {
            return;
        }
        byte[] buf = apdu.getBuffer();
        if (buf[ISO7816.OFFSET_INS] == INS_GET_W) {
            ECPublicKey pub = (ECPublicKey) kp.getPublic();
            short len = pub.getW(buf, (short) 0);
            apdu.setOutgoingAndSend((short) 0, len);
        } else {
            ISOException.throwIt(ISO7816.SW_INS_NOT_SUPPORTED);
        }
    }
}
