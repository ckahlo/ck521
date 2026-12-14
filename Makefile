# ck521 — Internet-Draft bauen
STEM = draft-kahlo-ck521-00

.PHONY: draft clean
draft:
	./build-rfc.sh

clean:
	rm -rf build
