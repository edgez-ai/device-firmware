#!/usr/bin/env python3
from pathlib import Path
import importlib.util,subprocess,tempfile,unittest,struct,re
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives import serialization
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('radar_package',ROOT/'firmware/scripts/radar_package.py');pkg=importlib.util.module_from_spec(spec);spec.loader.exec_module(pkg)
class RadarUpdate(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.tmp=tempfile.TemporaryDirectory();cls.d=Path(cls.tmp.name);cls.key=ec.generate_private_key(ec.SECP256R1());cls.pub=cls.d/'public.der';cls.pub.write_bytes(cls.key.public_key().public_bytes(serialization.Encoding.DER,serialization.PublicFormat.SubjectPublicKeyInfo));cls.binary=cls.d/'radar'
  flags=subprocess.check_output(['pkg-config','--cflags','--libs','openssl'],text=True).split()
  subprocess.run(['cc','-std=c11','-g','-Wno-deprecated-declarations','-fsanitize=address,undefined','-I'+str(ROOT/'firmware/src'),'-I'+str(ROOT/'firmware/lib/iwrl6432'),str(ROOT/'tests/native/radar_transfer.c'),str(ROOT/'firmware/src/radar_package.c'),str(ROOT/'firmware/src/radar_transfer.c'),str(ROOT/'firmware/lib/iwrl6432/iwrl6432_bootloader.c'),*flags,'-o',str(cls.binary)],check=True)
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def run_case(self,wire,mode=0,result=0):
  f=self.d/'candidate.bin';f.write_bytes(wire);subprocess.run([str(self.binary),str(f),str(self.pub),str(mode),str(result)],check=True)
 def package(self,n=8193,hardware="test-board"):
  image=bytearray((i*37)%256 for i in range(n))
  if n>=192:
   struct.pack_into('<6I',image,0,0x5254534d,1,0,0,0,n)
   struct.pack_into('<I',image,28,0x3551);struct.pack_into('<I',image,44,n-192);struct.pack_into('<I',image,188,0x444e454d)
  return pkg.package(bytes(image),self.key,1,hardware,'radar','v1.2.3')
 def test_valid_boundaries(self):
  for n in [193,239,240,241,1023,1024,1025,8193,512*1024]:
   with self.subTest(n=n):self.run_case(self.package(n),1)
 def test_signature_target_length_and_truncation(self):
  p=self.package();self.run_case(self.package(hardware="wrong-board"),result=6);bad=bytearray(p);bad[224]^=1;self.run_case(bad,result=5)
  bad=bytearray(p);bad[64]^=1;self.run_case(bad,result=5)
  self.run_case(p[:-1],result=5);self.run_case(p+b'x',result=5)
  self.run_case(p[:100],result=4)
 def test_chunk_corruption_and_order(self):
  p=self.package();bad=bytearray(p);bad[-1]^=1;self.run_case(bad,result=5)
  bad=bytearray(p);bad[288:292]=struct.pack('>I',1);self.run_case(bad,result=5)
  bad=bytearray(p);bad[296]^=1;self.run_case(bad,result=5)
 def test_uart_reject_and_cancel_and_second_pass_substitution(self):
  p=self.package()
  for mode,result in [(2,8),(3,8),(4,10),(5,5),(6,4),(7,8),(8,8),(9,8),(10,8),(11,0)]:
   with self.subTest(mode=mode):self.run_case(p,mode,result)
 def test_board_gate_and_version(self):
  source=self.d/'radar_port.c';source.write_text(re.sub(r'^#include [<"]zephyr/[^>"\n]+[>"]\n','',(ROOT/'firmware/src/radar_ota_port.c').read_text(),flags=re.M))
  for variant in ['', 'MISSING_GPIO','RESERVED_GPIO','LOW_POLARITY','SAME_GPIO','NO_PREFIX','WRONG_MODE']:
   binary=self.d/('port-'+variant)
   args=['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(ROOT/'firmware/src'),'-I'+str(ROOT/'firmware/lib/iwrl6432'),'-I'+str(ROOT/'tests/native'),'-include',str(ROOT/'tests/native/radar_port_shim.h')]
   if variant:args+=['-D'+variant]
   subprocess.run([*args,str(source),str(ROOT/'tests/native/radar_port.c'),'-o',str(binary)],check=True)
   subprocess.run([str(binary)],check=True)
 def test_crypto_thread_hooks(self):
  source=self.d/'radar_threads.c'
  text=(ROOT/'firmware/src/radar_tls_threads.c').read_text()
  text=re.sub(r'^#include [<"](?:zephyr/[^>"\n]+|mbedtls/threading.h)[>"]\n','',text,flags=re.M)
  source.write_text(text);binary=self.d/'threads'
  subprocess.run(['cc','-std=c11','-pthread','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(ROOT/'tests/native'),'-include',str(ROOT/'tests/native/radar_threads_shim.h'),str(source),str(ROOT/'tests/native/radar_threads.c'),'-o',str(binary)],check=True)
  subprocess.run([str(binary)],check=True)
 def test_component_model(self):
  w=ROOT/'third_party/wakaama';sources=[p for folder in ('core','data','coap','coap/er-coap-13') for p in sorted((w/folder).glob('*.c'))];binary=self.d/'model'
  subprocess.run(['cc','-std=c11','-D_POSIX_C_SOURCE=200809L','-DLWM2M_CLIENT_MODE','-DLWM2M_LITTLE_ENDIAN','-DLWM2M_SUPPORT_TLV','-DLWM2M_SUPPORT_SENML_JSON','-DLWM2M_COAP_DEFAULT_BLOCK_SIZE=256','-DLWM2M_COAP_MAX_MESSAGE_SIZE=1024','-DLWM2M_COAP_DEFAULT_MAX_RETRANSMIT=4','-DLWM2M_COAP_SEPARATE_TIMEOUT=15','-fsanitize=address,undefined','-g','-I'+str(ROOT/'firmware/src'),*['-I'+str(w/p) for p in ('include','core','coap')],str(ROOT/'tests/native/radar_update_model.c'),str(ROOT/'firmware/src/radar_update.c'),*map(str,sources),'-lm','-o',str(binary)],check=True)
  subprocess.run([str(binary)],check=True)
 def test_package_limits(self):
  for n in [0,1,191,512*1024+1]:
   with self.assertRaises(ValueError):self.package(n)
if __name__=='__main__':unittest.main()
