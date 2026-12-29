import os
import sqlite3

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric.mldsa import MLDSA65PrivateKey
from cryptography.hazmat.primitives.asymmetric.mlkem import MLKEM768PrivateKey
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

LABEL = b"TITUS/1:ML-KEM-768+HKDF-SHA256+AES-256-GCM"


def cipher(secret):
    kdf = HKDF(algorithm=hashes.SHA256(), length=32, salt=None, info=LABEL)
    return AESGCM(kdf.derive(secret))


db = sqlite3.connect(":memory:", isolation_level=None)
db.execute("CREATE TABLE orders (kem BLOB, nonce BLOB, box BLOB)")
author = MLDSA65PrivateKey.generate()
public = author.public_key()
recipient = MLKEM768PrivateKey.generate()
order = "42 | 2 carnets"
proof = author.sign(order.encode())

for received in [order, "42 | 20 carnets"]:
    try:
        public.verify(proof, received.encode())
    except InvalidSignature:
        print(f"REFUS | {received}")
        continue
    secret, kem = recipient.public_key().encapsulate()
    nonce = os.urandom(12)
    box = cipher(secret).encrypt(nonce, received.encode(), LABEL + kem)
    db.execute("INSERT INTO orders VALUES (?, ?, ?)", (kem, nonce, box))

rows = db.execute("SELECT kem, nonce, box FROM orders").fetchall()
print(len(rows))
for kem, nonce, box in rows:
    secret = recipient.decapsulate(kem)
    print(cipher(secret).decrypt(nonce, box, LABEL + kem).decode())
db.close()
