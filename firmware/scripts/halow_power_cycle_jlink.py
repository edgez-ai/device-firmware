#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Cold-cycle the HaLow rail on the verified EdgeZ nRF54L15 + FGH200M carrier.
GPIO bases/offsets are from Nordic nrf54l15_global.h and nrf54l15_types.h.
No flash writes, erases, recover or device-data backups.
"""
import argparse,time,pathlib,re,subprocess,shutil
import pylink
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--serial',required=True,type=int,help='Confirmed nRF54L15 probe serial')
parser.add_argument('--jlink-dll',type=pathlib.Path,help='Explicit J-Link library matching the installed Commander version')
parser.add_argument('--elf',required=True,type=pathlib.Path,help='Exact running firmware ELF, for RTT address')
parser.add_argument('--log',required=True,type=pathlib.Path,help='Local diagnostic log (not a device backup)')
parser.add_argument('--capture-seconds',type=int,default=50)
parser.add_argument('--settings-reference',type=pathlib.Path,help='Optional existing reference; never creates a backup')
parser.add_argument('--nm',default=shutil.which('arm-none-eabi-nm') or str(pathlib.Path.home()/'.platformio/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm'))
args=parser.parse_args()
if args.serial<=0 or not 1<=args.capture_seconds<=60:parser.error('Invalid probe serial or capture duration')
if args.jlink_dll and not args.jlink_dll.is_file():parser.error('J-Link library does not exist')
if args.settings_reference and (not args.settings_reference.is_file() or args.settings_reference.stat().st_size != 0xa000):
 parser.error('Settings reference must be an existing 40960-byte file')
elf=args.elf.resolve()
header=elf.read_bytes()[:20]
if header[:6]!=b'\x7fELF\x01\x01' or int.from_bytes(header[18:20],'little')!=40:parser.error('Expected an ELF32 ARM image')
nm=subprocess.check_output([args.nm,'-n',str(elf)],text=True)
rtt=int(re.search(r'^([0-9a-f]+) [BbDd] _SEGGER_RTT$',nm,re.M)[1],16)
ports={1:0x500d8200,2:0x50050400};pins={1:[4,5,6,7,10],2:[0,1,2,4]};spi=0x5004a000
library=pylink.library.Library(dllpath=str(args.jlink_dll)) if args.jlink_dll else None
j=pylink.JLink(lib=library);j.open(serial_no=args.serial);j.set_tif(pylink.enums.JLinkInterfaces.SWD);j.connect('NRF54L15_M33',speed=1000)
saved={};resumed=False;halted=False;mutated=False
rd=lambda a:j.memory_read32(a,1)[0]
wr=lambda a,v:j.memory_write32(a,[v])
try:
 j.rtt_start(block_address=rtt)
 for _ in range(50):
  if not j.rtt_read(0,8192):break
 j.halt();halted=True
 for port,items in pins.items():
  base=ports[port]
  for pin in items:saved[(port,pin)]=(rd(base+0x80+pin*4),(rd(base)>>pin)&1)
 if saved[(2,0)]!=(3,1):raise RuntimeError('Supply pin differs from verified board state; abort')
 # Reset before cycling the external rail, then hold at the reset vector.
 # Resetting again after rail-on can disturb its enable pin during boot.
 j.reset(halt=True)
 old_spi=rd(spi+0x500)
 mutated=True
 wr(spi+4,1);time.sleep(.05);wr(spi+0x500,0)
 if rd(spi+0x500)!=0:raise RuntimeError('SPI did not stop')
 for port,items in pins.items():
  base=ports[port]
  for pin in items:
   if (port,pin)==(2,0):continue
   if port==1 and pin in (4,5):wr(base+8,1<<pin);wr(base+0x80+pin*4,3)
   else:wr(base+0x80+pin*4,2)
 wr(ports[2]+8,1)
 wr(ports[2]+0x80,3)
 if rd(ports[2])&1:raise RuntimeError('Supply enable did not go low')
 print('HaLow P2.00 supply enable LOW; SPI disabled and radio signals isolated',flush=True)
 time.sleep(5.2)
 if rd(ports[2])&1 or rd(spi+0x500)!=0:raise RuntimeError('Power-off isolation was not retained')
 wr(ports[2]+4,1)
 if not rd(ports[2])&1:raise RuntimeError('Supply enable did not go high')
 print('HaLow P2.00 supply enable HIGH after 5.2 seconds; physical rail voltage not measured',flush=True)
 time.sleep(.5)
 j.restart();resumed=True
 data=bytearray();end=time.monotonic()+args.capture_seconds
 args.log.parent.mkdir(parents=True,exist_ok=True)
 with args.log.open('wb') as log:
  while time.monotonic()<end:
   chunk=bytes(j.rtt_read(0,8192));data.extend(chunk)
   if chunk:log.write(chunk);log.flush()
   time.sleep(.05)
 text=data.decode(errors='replace')
 selected=[line for line in text.splitlines() if any(k in line.lower() for k in ('stage=', 'result=', 'assert','timed out','mesh config','firmware downloaded','raw firmware','peer='))]
 for line in selected[-55:]:print(line)
 if args.settings_reference:
  print('Settings unchanged:',b''.join(bytes(j.memory_read8(a,4096)) for a in range(0x15c000,0x166000,4096))==args.settings_reference.read_bytes())
finally:
 if halted and not resumed and mutated:
  wr(ports[2]+4,1)
  for (port,pin),(cnf,value) in saved.items():
   base=ports[port];wr(base+(4 if value else 8),1<<pin);wr(base+0x80+4*pin,cnf)
  wr(spi+0x500,0)
  j.restart()
 elif halted and not resumed:
  j.restart()
 j.close()
