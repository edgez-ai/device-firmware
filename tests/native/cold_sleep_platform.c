/* Source-included by test_deep_sleep.py after Zephyr-only includes are stripped. */
static int settings_load_subtree(const char *name) {assert(!strcmp(name,"coldslp"));return pending?load("pending",checkpoint_size,read_checkpoint,NULL):0;}
int main(void) {
 assert(halow_deep_sleep_validate(0)==-EINVAL);
 busy=true;assert(halow_deep_sleep_validate(20)==-EBUSY);busy=false;
 cfg.mode=1;imu_rc=-EAGAIN;
 assert(halow_deep_sleep_enter(20,3)==-EAGAIN && !pending && !timer_armed);
 imu_rc=0;shutdown_rc=5;
 assert(halow_deep_sleep_enter(20,3)==-EIO && !timer_armed && !held && reconnects==1);
 shutdown_rc=0;save_rc=-ENOSPC;
 assert(halow_deep_sleep_enter(20,3)==-ENOSPC && !pending && !timer_armed && !held);
 save_rc=0;timer_rc=-ENOMEM;
 assert(halow_deep_sleep_enter(20,3)==-ENOMEM && !pending && !timer_armed && !held);
 timer_rc=0;
 if(!setjmp(off)) {halow_deep_sleep_enter(20,3);abort();}
 assert(pending && timer_armed && rails_off);
 cause=RESET_CLOCK;irq_level=1;ticks+=5000000;
 halow_deep_sleep_boot();
 assert(!pending && report_reason==2 && report_cycles==4 && report_elapsed==5000);
 /* Orientation and timer share same policy. Never confuse an unrelated reset. */
 for(int mode=0;mode<=2;++mode) {
   timer_armed=false;interrupts_off=false;rails_off=false;cfg.mode=mode;
   if(!setjmp(off)) {halow_deep_sleep_enter(20,7);abort();}
   cause=RESET_CLOCK;irq_level=mode?1:0;ticks+=20000000;
   halow_deep_sleep_boot();
   assert(report_reason==(mode==0?1:mode==1?2:3) && report_cycles==8);
 }
 timer_armed=false;interrupts_off=false;rails_off=false;
 if(!setjmp(off)) {halow_deep_sleep_enter(20,99);abort();}
 cause=RESET_SOFTWARE;report_reason=0;halow_deep_sleep_boot();assert(report_reason==0 && !pending);
 return 0;
}
