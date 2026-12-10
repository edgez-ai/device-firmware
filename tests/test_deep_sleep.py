#!/usr/bin/env python3
"""Native fault/boot tests of the real nRF cold-sleep platform source."""
from pathlib import Path
import re,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[1]
class DeepSleep(unittest.TestCase):
 def test_terminal_backend_and_cold_boot(self):
  source=(ROOT/'firmware/src/halow_deep_sleep.c').read_text()
  source=re.sub(r'^#include .*\n','',source,flags=re.M)
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp); c=p/'cold.c';binary=p/'cold'
   c.write_text('#include "cold_sleep_platform.h"\n'+source+'\n'+(ROOT/'tests/native/cold_sleep_platform.c').read_text())
   subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(ROOT/'tests/native'),'-I'+str(ROOT/'firmware/src'),str(c),'-o',str(binary)],check=True)
   subprocess.run([str(binary)],check=True)
 def test_esp_execute_and_step(self):
  source=(ROOT/'firmware/esp32/main/dev01_sleep.c').read_text()
  def function(start):
   a=source.index(start); b=source.index('{',a); depth=1; end=b+1
   while depth:
    depth+=(source[end]=='{')-(source[end]=='}');end+=1
   return source[a:end]
  actual=function('static void abort_mcu_sleep(')+'\n'+function('static uint8_t execute_sleep(')+'\n'+function('void dev01_sleep_step(')
  harness=(ROOT/'tests/native/cold_sleep_esp.c').read_text().replace('/* INSERT_ACTUAL_FUNCTIONS */',actual)
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);c=p/'esp.c';binary=p/'esp';c.write_text(harness)
   subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-DLWM2M_CLIENT_MODE','-I'+str(ROOT/'tests/native'),'-I'+str(ROOT/'third_party/wakaama/include'),'-I'+str(ROOT/'firmware/esp32/main/include'),str(c),'-o',str(binary)],check=True)
   subprocess.run([str(binary)],check=True)
 def test_real_shared_imu_level_sense(self):
  source=(ROOT/'firmware/src/sensors_hw.c').read_text()
  a=source.index('int board_imu_wake_system_off(void)');b=source.index('int board_imu_wake_arm(',a)
  harness=r"""
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#define GPIO_ACTIVE_LOW 1
#define GPIO_INT_LEVEL_ACTIVE 3
#define atomic_get(p) (*(p))
static int wake_armed,wake_fired,pin_level,error,configured;
static struct {int dt_flags;} imu_irq;
static bool board_imu_wake_fired(void) {return wake_fired;}
#define gpio_pin_get_dt(p) ((void)(p),pin_level)
#define gpio_pin_interrupt_configure_dt(p,f) ((void)(p),configured=(f),error)
/* FUNCTION */
int main(void) {
 assert(board_imu_wake_system_off()==-EAGAIN);
 wake_armed=1;wake_fired=1;assert(board_imu_wake_system_off()==-EAGAIN);
 wake_fired=0;imu_irq.dt_flags=GPIO_ACTIVE_LOW;assert(board_imu_wake_system_off()==-ENOTSUP);
 imu_irq.dt_flags=0;error=-EIO;assert(board_imu_wake_system_off()==-EIO);
 error=0;pin_level=1;assert(board_imu_wake_system_off()==-EAGAIN);
 pin_level=-EIO;assert(board_imu_wake_system_off()==-EIO);
 pin_level=0;assert(board_imu_wake_system_off()==0 && configured==GPIO_INT_LEVEL_ACTIVE);
 return 0;
}
""".replace('/* FUNCTION */',source[a:b])
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);c=p/'imu.c';binary=p/'imu';c.write_text(harness)
   subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',str(c),'-o',str(binary)],check=True)
   subprocess.run([str(binary)],check=True)
if __name__=='__main__':unittest.main()
