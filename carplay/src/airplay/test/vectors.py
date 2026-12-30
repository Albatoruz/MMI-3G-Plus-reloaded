"""Known answers for test_apcrypto.c from other implementations: Python's big numbers (SRP) and its cryptography package. python -I vectors.py > vectors.h"""
import hashlib, os, random, re, sys
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from cryptography.hazmat.primitives import hashes
R = random.Random(7); rb = lambda n: bytes(R.randrange(256) for _ in range(n)); H = lambda *a: hashlib.sha512(b''.join(a)).digest(); I = lambda b: int.from_bytes(b, 'big')
def arr(n, b): print('static const unsigned char %s[%d] = {%s};' % (n, len(b), ','.join(map(str, b))))
N = I(bytes.fromhex(''.join(re.findall(r'"([0-9A-F]{40,})"', open(sys.argv[1]).read().split('N3072[]')[1]))))
assert N.bit_length() == 3072 and pow(2, N - 1, N) == 1 and pow(2, (N - 1) // 2 - 1, (N - 1) // 2) == 1      # a safe prime: copied right
P = lambda x: x.to_bytes(384, 'big'); M = lambda x: x.to_bytes((x.bit_length() + 7) // 8, 'big')
salt, b, a = rb(16), rb(32), rb(32); u_, c = b'Pair-Setup', b'3939'
x = I(H(salt, H(u_, b':', c))); v = pow(5, x, N); k = I(H(P(N), P(5))); B = (k * v + pow(5, I(b), N)) % N; A = pow(5, I(a), N); u = I(H(P(A), P(B)))
K = H(M(pow((B - k * v) % N, I(a) + u * x, N))); M1 = H(bytes(i ^ j for i, j in zip(H(P(N)), H(b'\5'))), H(u_), salt, M(A), M(B), K); M2 = H(M(A), M1, K)
for n, d in (('s_N', P(N)), ('s_salt', salt), ('s_b', b), ('s_B', P(B)), ('s_A', P(A)), ('s_M1', M1), ('s_M2', M2), ('s_K', K)): arr(n, d)
seed, msg = rb(32), rb(97); e = Ed25519PrivateKey.from_private_bytes(seed); arr('e_seed', seed); arr('e_msg', msg); arr('e_pub', e.public_key().public_bytes_raw()); arr('e_sig', e.sign(msg))
s1, s2 = rb(32), rb(32); p2 = X25519PrivateKey.from_private_bytes(s2).public_key(); arr('x_s', s1); arr('x_p', p2.public_bytes_raw()); arr('x_o', X25519PrivateKey.from_private_bytes(s1).exchange(p2))
key, nonce, aad, txt = rb(32), bytes(4) + b'PS-Msg05', rb(5), rb(200); arr('c_k', key); arr('c_aad', aad); arr('c_t', txt); arr('c_o', ChaCha20Poly1305(key).encrypt(nonce, txt, aad))
arr('h_o', HKDF(hashes.SHA512(), 32, b'Control-Salt', b'Control-Read-Encryption-Key').derive(key))
