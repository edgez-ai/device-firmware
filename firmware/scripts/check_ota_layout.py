#!/usr/bin/env python3
"""Read-only nRF54 OTA capacity audit. Exit 2 when the configured image cannot OTA.
Header/TLV/trailer values are explicit budgets, not a measured signed image.
"""
import argparse,json,re
from pathlib import Path

def audit(folder,header=512,tlv=256,trailer=4096,signed=None):
 folder=Path(folder);cfg=(folder/'.config').read_text();dts=(folder/'zephyr.dts').read_text()
 areas={}
 for label in ['boot_partition','slot0_partition','slot1_partition','storage_partition','factory_partition']:
  m=re.search(r'\b'+label+r':[^{}]*\{[^{}]*?reg\s*=\s*<\s*(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\s*>',dts,re.S)
  if m:areas[label]={'offset':int(m[1],16),'size':int(m[2],16)}
 n=re.search(r'cpuapp_rram:[^{}]*\{(.*?)partitions\s*\{',dts,re.S)
 m=re.search(r'\breg\s*=\s*<\s*0x0\s+(0x[0-9a-f]+)\s*>',n[1]) if n else None
 total=int(m[1],16) if m else None
 raw=(folder/'zephyr.bin').stat().st_size
 enabled='CONFIG_BOOTLOADER_MCUBOOT=y' in cfg
 offset=int(re.search(r'^CONFIG_FLASH_LOAD_OFFSET=(.*)$',cfg,re.M)[1],0)
 smallest=min(areas[k]['size'] for k in ['slot0_partition','slot1_partition'])
 budget=header+tlv+trailer
 return {'chip':'nRF54L15','internal_rram_bytes':total,'raw_bin_bytes':raw,
  'signed_image_bytes':Path(signed).stat().st_size if signed else None,'mcuboot_enabled':enabled,
  'application_offset':offset,'partitions':areas,'raw_over_slot_bytes':max(0,raw-smallest),
  'assumed_overheads':{'header':header,'signature_tlv':tlv,'trailer':trailer},
  'budgeted_payload_capacity':smallest-budget,'budgeted_deficit':max(0,raw+budget-smallest),
  'capacity_and_boot_config_ok':bool(enabled and offset==areas['slot0_partition']['offset'] and areas['slot0_partition']['offset']+areas['slot0_partition']['size']<=areas['slot1_partition']['offset'] and raw+budget<=smallest),
  'note':'No hardware inspected. Budgets exclude any algorithm-specific extra swap sector; linker/bin are not a signed MCUboot image.'}
def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('zephyr_directory',type=Path)
 p.add_argument('--header',type=int,default=512);p.add_argument('--tlv',type=int,default=256);p.add_argument('--trailer',type=int,default=4096)
 p.add_argument('--signed',type=Path);a=p.parse_args()
 if min(a.header,a.tlv,a.trailer)<0:p.error('negative budget')
 r=audit(a.zephyr_directory,a.header,a.tlv,a.trailer,a.signed);print(json.dumps(r,indent=2))
 return 0 if r['capacity_and_boot_config_ok'] else 2
if __name__=='__main__':raise SystemExit(main())
