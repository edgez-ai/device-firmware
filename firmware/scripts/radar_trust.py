#!/usr/bin/env python3
"""Embed PUBLIC P256 verification key and TLS CA; never accepts a private key."""
import argparse,base64
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--key',default='');p.add_argument('--ca',default='');p.add_argument('--output',type=Path,required=True);a=p.parse_args()
key=bytes(65);ca=b''
if bool(a.key)!=bool(a.ca):p.error('provide both public key and CA certificate')
if a.key:
 pem=Path(a.key).read_text();head='-----BEGIN PUBLIC KEY-----';tail='-----END PUBLIC KEY-----'
 if not pem.strip().startswith(head) or not pem.strip().endswith(tail):p.error('PUBLIC KEY SPKI PEM required')
 der=base64.b64decode(''.join(pem.replace(head,'').replace(tail,'').split()),validate=True)
 prefix=bytes.fromhex('3059301306072a8648ce3d020106082a8648ce3d030107034200')
 if len(der)!=len(prefix)+65 or not der.startswith(prefix) or der[len(prefix)]!=4:p.error('uncompressed P256 public key required')
 key=der[len(prefix):];ca=Path(a.ca).read_bytes()
 if not ca or len(ca)>4096 or b'PRIVATE KEY' in ca or not ca.startswith(b'-----BEGIN CERTIFICATE-----'):p.error('CA certificate PEM required, max4096B')
 ca+=b'\0'
a.output.write_text('#pragma once\n#define RADAR_HAS_TRUST '+str(int(bool(a.key)))+'\nstatic const unsigned char radar_public_key[65]={'+','.join(map(str,key))+'};\nstatic const unsigned char radar_ca[]={'+(','.join(map(str,ca)) if ca else '0')+'};\n')
