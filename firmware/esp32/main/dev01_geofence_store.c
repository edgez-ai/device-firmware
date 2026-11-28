/* SPDX-License-Identifier: Apache-2.0 */
#include "geofence.h"
#include "device_event.h"
#include "nvs.h"
static int save(const uint8_t *record, size_t length) {
    nvs_handle_t handle;
    esp_err_t rc=nvs_open("ezgeofence",NVS_READWRITE,&handle);
    if (rc!=ESP_OK) return -1;
    rc=nvs_set_blob(handle,"definitions",record,length);
    if (rc==ESP_OK) rc=nvs_commit(handle);
    nvs_close(handle); return rc==ESP_OK ? 0 : -1;
}
int geofence_platform_init(void) {
    device_event_init(); geofence_init(save);
    nvs_handle_t handle;
    esp_err_t rc=nvs_open("ezgeofence",NVS_READONLY,&handle);
    if (rc==ESP_ERR_NVS_NOT_FOUND) return 0;
    if (rc!=ESP_OK) {geofence_init(NULL);return -1;}
    static uint8_t record[GEOFENCE_RECORD_SIZE]; size_t length=sizeof(record);
    rc=nvs_get_blob(handle,"definitions",record,&length);
    nvs_close(handle);
    if (rc==ESP_ERR_NVS_NOT_FOUND) return 0;
    int result=rc==ESP_OK ? geofence_restore(record,length) : -1;
    if (result) geofence_init(NULL);
    return result;
}
