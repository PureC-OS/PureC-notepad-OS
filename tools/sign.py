#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 pablaofficeal, PureC OS
# Подпись пакета в формате pkg: ECDSA P-256 поверх SHA-512. Сразу проверяется открытым ключом из репозитория:
# если секрет в CI подменили или перепутали, релиз не выйдет.
# sign.py закрытый.pem открытый.pub пакет
import hashlib
import sys

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, utils

private, public, package = sys.argv[1:4]
with open(private, "rb") as f:
    key = serialization.load_pem_private_key(f.read(), None)
with open(public) as f:
    point = bytes.fromhex(f.read().strip())
with open(package, "rb") as f:
    digest = hashlib.sha512(f.read()).digest()
algorithm = ec.ECDSA(utils.Prehashed(hashes.SHA512()))
signature = key.sign(digest, algorithm)
ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), point).verify(signature, digest, algorithm)
with open(package + ".sig", "wb") as f:
    f.write(signature)
print("signed", package)
