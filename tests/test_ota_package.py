#!/usr/bin/env python3
"""Host signing fixtures stay in memory; no deployment key or hardware involved."""
import importlib.util,struct,unittest,hashlib
from pathlib import Path
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec,utils
from cryptography.exceptions import InvalidSignature
S=importlib.util.spec_from_file_location('ota_package',Path(__file__).resolve().parents[1]/'firmware/scripts/ota_package.py')
M=importlib.util.module_from_spec(S);S.loader.exec_module(M)
class Package(unittest.TestCase):
 def test_signature_and_bounds(self):
  key=ec.generate_private_key(ec.SECP256R1());image=bytes(range(256))*8
  package=M.package(image,key,2,'mm8108_halow_usb','EZ-DEV01','v2')
  self.assertEqual(len(package),224+len(image));self.assertEqual(package[224:],image)
  self.assertEqual(struct.unpack('>I',package[12:16])[0],len(image))
  self.assertEqual(package[128:160],hashlib.sha256(image).digest())
  signature=utils.encode_dss_signature(int.from_bytes(package[160:192],'big'),int.from_bytes(package[192:224],'big'))
  key.public_key().verify(signature,package[:160],ec.ECDSA(hashes.SHA256()))
  for offset in [0,12,16,32,64,96,128]:
   bad=bytearray(package[:160]);bad[offset]^=1
   with self.assertRaises(InvalidSignature):key.public_key().verify(signature,bytes(bad),ec.ECDSA(hashes.SHA256()))
  wrong=ec.generate_private_key(ec.SECP256R1())
  with self.assertRaises(InvalidSignature):wrong.public_key().verify(signature,package[:160],ec.ECDSA(hashes.SHA256()))
  with self.assertRaises(ValueError):M.package(b'',key,2,'p','t','v')
  with self.assertRaises(ValueError):M.package(image,key,0,'p','t','v')
  with self.assertRaises(ValueError):M.package(image,key,2,'x'*32,'t','v')
  with self.assertRaises(ValueError):M.package(bytes(0x300001),key,2,'p','t','v')
if __name__=='__main__':unittest.main()
