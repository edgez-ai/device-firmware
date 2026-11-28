/* SPDX-License-Identifier: Apache-2.0 */
#include "geofence.h"
#include "device_event.h"
#include <errno.h>
#include <string.h>
#include <zephyr/settings/settings.h>
static int load_error;
static int load(const char *name, size_t length, settings_read_cb read, void *arg) {
    if (strcmp(name,"definitions")) return -ENOENT;
    static uint8_t record[GEOFENCE_RECORD_SIZE];
    if (length>sizeof(record) || read(arg,record,length)!=(ssize_t)length || geofence_restore(record,length)) {
        load_error=-EINVAL; return load_error;
    }
    return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(edgez_geofence,"ezgeofence",NULL,load,NULL,NULL);
static int save(const uint8_t *record, size_t length) {
    return settings_save_one("ezgeofence/definitions",record,length);
}
int geofence_platform_init(void) {
    device_event_init(); geofence_init(save); load_error=0;
    int rc=settings_subsys_init();
    if (!rc) rc=settings_load_subtree("ezgeofence");
    if (!rc) rc=load_error; /* Zephyr settings intentionally swallows h_set errors. */
    if (rc) geofence_init(NULL); /* Preserve corrupt storage; leave other objects usable. */
    return rc;
}
