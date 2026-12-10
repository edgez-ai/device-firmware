#!/usr/bin/env python3
"""Signed IWRL6432 package with bounded-memory per-block Merkle proofs.
No signing key is generated or copied. Requires cryptography. Target version
must match the external application's configured version response.
"""
import argparse,hashlib,struct
from pathlib import Path
from cryptography.hazmat.primitives import hashes,serialization
from cryptography.hazmat.primitives.asymmetric import ec,utils
BLOCK=1024
HEADER=288
def token(s):
 b=s.encode('ascii')
 if not b or len(b)>31 or any(x<33 or x>126 for x in b):raise ValueError('metadata must be1..31 printable ASCII bytes')
 return b.ljust(32,b'\0')
def digest(b):return hashlib.sha256(b).digest()
def package(image,key,revision,hardware,project,version):
 if len(image)<192 or len(image)>512*1024 or not 0<revision<=0xffffffff:raise ValueError('size/revision invalid (META_IMAGE1 budget512KiB)')
 if not isinstance(key,ec.EllipticCurvePrivateKey) or not isinstance(key.curve,ec.SECP256R1):raise ValueError('P256 key required')
 if struct.unpack_from('<I',image)[0]!=0x5254534d or struct.unpack_from('<I',image,188)[0]!=0x444e454d or struct.unpack_from('<I',image,20)[0]!=len(image):raise ValueError('TI multicore appimage header required')
 chunks=[image[i:i+BLOCK] for i in range(0,len(image),BLOCK)];n=len(chunks);depth=(n-1).bit_length()
 levels=[[digest(b'\0'+struct.pack('>II',i,len(c))+c) for i,c in enumerate(chunks)]+[digest(b'\2'+struct.pack('>I',i)) for i in range(n,1<<depth)]]
 for _ in range(depth):levels.append([digest(b'\1'+a+b) for a,b in zip(levels[-1][::2],levels[-1][1::2])])
 signed=struct.pack('>8s6I',b'EZRAD1\r\n',1,len(image),revision,BLOCK,n,depth)+token('IWRL6432')+token(hardware)+token(project)+token(version)+digest(image)+levels[-1][0]
 assert len(signed)==224
 r,s=utils.decode_dss_signature(key.sign(signed,ec.ECDSA(hashes.SHA256())));out=bytearray(signed+r.to_bytes(32,'big')+s.to_bytes(32,'big'))
 for i,c in enumerate(chunks):
  out.extend(struct.pack('>II',i,len(c)))
  for d in range(depth):out.extend(levels[d][(i>>d)^1])
  out.extend(c)
 return bytes(out)
def main():
 p=argparse.ArgumentParser(description=__doc__)
 for n in ['image','signing-key','output']:p.add_argument('--'+n,type=Path,required=True)
 p.add_argument('--revision',type=int,required=True)
 for n in ['hardware','project','version']:p.add_argument('--'+n,required=True)
 a=p.parse_args();key=serialization.load_pem_private_key(a.signing_key.read_bytes(),password=None)
 a.output.write_bytes(package(a.image.read_bytes(),key,a.revision,a.hardware,a.project,a.version))
if __name__=='__main__':main()
