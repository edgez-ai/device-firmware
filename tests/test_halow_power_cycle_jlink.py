"""Exercise board guards and failure recovery without connecting a probe."""
import contextlib
import io
from pathlib import Path
import runpy
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

SCRIPT=Path(__file__).resolve().parents[1]/'firmware/scripts/halow_power_cycle_jlink.py'
P1,P2,SPI=0x500d8200,0x50050400,0x5004a000
class Probe:
 def __init__(self,wrong=False,fail=False):
  self.mem={P1:0xb0,P2:1,SPI+0x500:7}
  for base,pins in [(P1,[4,5,6,7,10]),(P2,[0,1,2,4])]:
   for pin in pins:self.mem[base+0x80+4*pin]=3
  if wrong:self.mem[P2+0x80]=2
  self.before=dict(self.mem);self.writes=[];self.fail=fail;self.resets=0;self.restarts=0
 def memory_read32(self,a,n):return [self.mem.get(a+4*i,0) for i in range(n)]
 def memory_write32(self,a,values):
  if a==P2+4 and self.fail:
   self.fail=False;raise RuntimeError('Injected power-on write failure')
  v=values[0];self.writes.append((a,v))
  if a==SPI+4:return
  for base in (P1,P2):
   if a==base+4:self.mem[base]|=v;return
   if a==base+8:self.mem[base]&=~v;return
  self.mem[a]=v
 def reset(self,**kw):self.resets+=1
 def restart(self):self.restarts+=1
 def rtt_read(self,*args):return []
 def __getattr__(self,name):return lambda *a,**kw:None
class RecoveryTests(unittest.TestCase):
 def execute(self,probe):
  with tempfile.TemporaryDirectory() as temp:
   root=Path(temp);elf=root/'firmware.elf';h=bytearray(20);h[:6]=b'\x7fELF\x01\x01';h[18]=40;elf.write_bytes(h)
   api=types.SimpleNamespace(JLink=lambda:probe,enums=types.SimpleNamespace(JLinkInterfaces=types.SimpleNamespace(SWD=1)))
   argv=[str(SCRIPT),'--serial','607000398','--elf',str(elf),'--log',str(root/'log'),'--capture-seconds','1']
   with patch.dict(sys.modules,{'pylink':api}),patch.object(sys,'argv',argv),patch('subprocess.check_output',return_value='20001000 B _SEGGER_RTT\n'),patch('time.sleep'),patch('time.monotonic',side_effect=[0,2]),contextlib.redirect_stdout(io.StringIO()):
    runpy.run_path(str(SCRIPT),run_name='__main__')
 def test_wrong_board_state_never_writes_registers(self):
  p=Probe(wrong=True)
  with self.assertRaisesRegex(RuntimeError,'Supply pin differs'):self.execute(p)
  self.assertEqual(p.writes,[]);self.assertEqual(p.restarts,1);self.assertEqual(p.resets,0)
 def test_power_on_failure_restores_pins_spi_and_reboots(self):
  p=Probe(fail=True)
  with self.assertRaisesRegex(RuntimeError,'Injected'):self.execute(p)
  expected=dict(p.before);expected[SPI+0x500]=0
  self.assertEqual(p.mem,expected);self.assertEqual(p.resets,1);self.assertEqual(p.restarts,1)
 def test_normal_path_only_cycles_confirmed_supply(self):
  p=Probe();self.execute(p)
  self.assertIn((P2+8,1),p.writes);self.assertIn((P2+4,1),p.writes)
  self.assertEqual(p.resets,1);self.assertEqual(p.restarts,1)
  self.assertTrue(all(P1<=a<P1+0x100 or P2<=a<P2+0x100 or a in (SPI+4,SPI+0x500) for a,_ in p.writes))
if __name__=='__main__':unittest.main()
