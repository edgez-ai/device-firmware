/* SPDX-License-Identifier: Apache-2.0 */
#include "firmware_update.h"
#include "ota_manifest.h"
#include "ota_public_key.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"
#include "mbedtls/ecdsa.h"
#include "nvs.h"
#include <stdatomic.h>
#include <time.h>
#include <string.h>

/* Only the worker touches a download handle/client. LwM2M polls atomics; it
 * never blocks on HTTP, and no worker thread calls Wakaama. */
static atomic_int phase, outcome;
static atomic_bool cancel_requested;
static char url[256];
static const esp_partition_t *candidate;
static struct ota_manifest manifest;
static bool staged, trial, reject_trial;
static int64_t trial_started;
static uint32_t minimum_revision;
struct pending { uint32_t magic,address,revision; };
static struct pending pending;
static int64_t now(void) {return esp_timer_get_time()/1000;}
int64_t fw_backend_now_ms(void) {return now();}
static int record_result(int result,bool clear) {
    nvs_handle_t n;
    if(nvs_open("ezota",NVS_READWRITE,&n)!=ESP_OK)return FW_FAILED;
    esp_err_t rc=nvs_set_i32(n,"result",result);
    if(clear && rc==ESP_OK) {rc=nvs_erase_key(n,"pending");if(rc==ESP_ERR_NVS_NOT_FOUND)rc=ESP_OK;}
    if(rc==ESP_OK)rc=nvs_commit(n);
    nvs_close(n);return rc==ESP_OK?result:FW_FAILED;
}
int fw_backend_init(void) {
    atomic_store(&phase,FW_IDLE);atomic_store(&outcome,FW_INITIAL);atomic_store(&cancel_requested,false);
    candidate=NULL;staged=false;trial=reject_trial=false;minimum_revision=EDGEZ_OTA_REVISION;
    const esp_partition_t *running=esp_ota_get_running_partition();
    int32_t result=FW_INITIAL;nvs_handle_t n;
    esp_err_t opened=nvs_open("ezota",NVS_READONLY,&n);
    if(opened==ESP_OK) {
        uint32_t minimum=0;size_t size=sizeof(pending);
        if(nvs_get_u32(n,"minimum",&minimum)==ESP_OK && minimum>minimum_revision)minimum_revision=minimum;
        (void)nvs_get_i32(n,"result",&result);
        bool have=nvs_get_blob(n,"pending",&pending,&size)==ESP_OK && size==sizeof(pending) && pending.magic==0x455a4f31;
        nvs_close(n);
        if(have) {
            if(running && running->address==pending.address) {
                trial=true;trial_started=now();
                reject_trial=pending.revision!=EDGEZ_OTA_REVISION;
                result=FW_INITIAL;
            } else result=record_result(FW_FAILED,true); /* Bootloader rolled back or selection never committed. */
        }
    } else if(opened!=ESP_ERR_NVS_NOT_FOUND)result=FW_FAILED;
    if(result<0 || result>9)result=FW_FAILED;
    ESP_LOGI("ez_ota","Object 5 HTTPS pull: %s",fw_backend_supported()?"enabled":"blocked: provision public key/revision and rollback bootloader first");
    return result;
}
bool fw_backend_supported(void) {
#if defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE)
    return EDGEZ_OTA_HAS_KEY && EDGEZ_OTA_REVISION>0;
#else
    return false;
#endif
}
static int signature(const uint8_t *h) {
    uint8_t digest[32];
    if(mbedtls_sha256(h,OTA_SIGNED_SIZE,digest,0))return FW_INTEGRITY;
    mbedtls_ecp_group group;mbedtls_ecp_point pub;mbedtls_mpi r,s;
    mbedtls_ecp_group_init(&group);mbedtls_ecp_point_init(&pub);mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);
    int rc=mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_SECP256R1);
    if(!rc)rc=mbedtls_ecp_point_read_binary(&group,&pub,edgez_ota_public_key,65);
    if(!rc)rc=mbedtls_ecp_check_pubkey(&group,&pub);
    if(!rc)rc=mbedtls_mpi_read_binary(&r,h+160,32);
    if(!rc)rc=mbedtls_mpi_read_binary(&s,h+192,32);
    if(!rc)rc=mbedtls_ecdsa_verify(&group,digest,32,&pub,&r,&s);
    mbedtls_mpi_free(&s);mbedtls_mpi_free(&r);mbedtls_ecp_point_free(&pub);mbedtls_ecp_group_free(&group);
    return rc?FW_INTEGRITY:FW_INITIAL;
}
static int read_exact(esp_http_client_handle_t client,uint8_t *out,size_t size,int64_t deadline) {
    size_t at=0;
    while(at<size) {
        if(atomic_load(&cancel_requested))return FW_INITIAL;
        if(now()>deadline)return FW_CONNECTION_LOST;
        int n=esp_http_client_read(client,(char *)out+at,size-at);
        if(n<=0)return FW_CONNECTION_LOST;
        at+=(size_t)n;
    }
    return -1; /* Entire requested region available; 0 is cancellation. */
}
static void worker(void *unused) {
    (void)unused;int result=FW_FAILED;esp_ota_handle_t handle=0;bool open_handle=false;
    esp_http_client_config_t cfg={.url=url,.crt_bundle_attach=esp_crt_bundle_attach,
        .timeout_ms=5000,.buffer_size=1024,.disable_auto_redirect=true,.keep_alive_enable=false};
    esp_http_client_handle_t client=esp_http_client_init(&cfg);
    mbedtls_sha256_context hash;mbedtls_sha256_init(&hash);
    if(!client) {result=FW_NO_RAM;goto done;}
    if(time(NULL)<1700000000) {result=FW_CONNECTION_LOST;goto done;} /* Never disable certificate-time validation. */
    if(esp_http_client_open(client,0)!=ESP_OK) {result=FW_CONNECTION_LOST;goto done;}
    int64_t length=esp_http_client_fetch_headers(client);
    if(esp_http_client_get_status_code(client)!=200 || length<OTA_HEADER_SIZE ||
        esp_http_client_is_chunked_response(client)) {result=FW_CONNECTION_LOST;goto done;}
    uint8_t header[OTA_HEADER_SIZE];int64_t deadline=now()+300000;
    int read=read_exact(client,header,sizeof(header),deadline);
    if(read!=-1) {result=read;goto done;}
    const esp_partition_t *running=esp_ota_get_running_partition();
    candidate=esp_ota_get_next_update_partition(NULL);
    if(!candidate || !running || candidate->type!=ESP_PARTITION_TYPE_APP || candidate->address==running->address ||
        candidate->size<OTA_HEADER_SIZE || length>(int64_t)candidate->size+OTA_HEADER_SIZE) {result=FW_NO_SPACE;goto done;}
    const esp_app_desc_t *current=esp_app_get_description();
    result=ota_manifest_parse(header,candidate->size,minimum_revision,current->project_name,"EZ-DEV01",&manifest);
    if(result)goto done;
    if(length!=(int64_t)OTA_HEADER_SIZE+manifest.size) {result=FW_INTEGRITY;goto done;}
    result=signature(header);if(result)goto done;
    /* Header is authenticated and size bounded BEFORE the first flash erase. */
    if(esp_ota_begin(candidate,manifest.size,&handle)!=ESP_OK) {result=FW_FAILED;goto done;}
    open_handle=true;
    if(mbedtls_sha256_starts(&hash,0)) {result=FW_FAILED;goto done;}
    uint8_t chunk[1024];size_t offset=0;
    while(offset<manifest.size) {
        size_t n=manifest.size-offset;if(n>sizeof(chunk))n=sizeof(chunk);
        read=read_exact(client,chunk,n,deadline);if(read!=-1) {result=read;goto done;}
        if(mbedtls_sha256_update(&hash,chunk,n) || esp_ota_write(handle,chunk,n)!=ESP_OK) {result=FW_FAILED;goto done;}
        offset+=n;
    }
    uint8_t digest[32];
    if(mbedtls_sha256_finish(&hash,digest) || memcmp(digest,manifest.digest,32)) {result=FW_INTEGRITY;goto done;}
    esp_err_t end=esp_ota_end(handle);open_handle=false;
    if(end!=ESP_OK) {result=FW_INTEGRITY;goto done;}
    esp_app_desc_t next;
    if(esp_ota_get_partition_description(candidate,&next)!=ESP_OK ||
        strncmp(next.project_name,manifest.project,sizeof(next.project_name)) ||
        strncmp(next.version,manifest.version,sizeof(next.version))) {result=FW_UNSUPPORTED_PACKAGE;goto done;}
    if(atomic_load(&cancel_requested)) {result=FW_INITIAL;goto done;}
    staged=true;result=FW_INITIAL;
 done:
    if(open_handle)esp_ota_abort(handle);
    if(client) {esp_http_client_close(client);esp_http_client_cleanup(client);}
    mbedtls_sha256_free(&hash);
    if(atomic_load(&cancel_requested)) {staged=false;result=FW_INITIAL;}
    if(record_result(result,false)==FW_FAILED && result!=FW_FAILED) {staged=false;result=FW_FAILED;}
    atomic_store(&outcome,result);
    atomic_store(&phase,staged?FW_DOWNLOADED:FW_IDLE); /* Release/acquire publishes candidate/manifest. */
    vTaskDelete(NULL);
}
int fw_backend_start(const char *uri) {
    if(!fw_backend_supported())return FW_UNSUPPORTED_PACKAGE;
    if(trial || atomic_load(&phase)!=FW_IDLE)return FW_FAILED;
    if(record_result(FW_CONNECTION_LOST,false)!=FW_CONNECTION_LOST)return FW_FAILED; /* Persist interrupted-download result before starting. */
    staged=false;strlcpy(url,uri,sizeof(url));atomic_store(&cancel_requested,false);
    atomic_store(&outcome,FW_INITIAL);atomic_store(&phase,FW_DOWNLOADING);
    if(xTaskCreate(worker,"ota_download",8192,NULL,3,NULL)!=pdPASS) {atomic_store(&phase,FW_IDLE);record_result(FW_NO_RAM,false);return FW_NO_RAM;}
    return FW_INITIAL;
}
int fw_backend_poll(int *result) {
    if(trial && (reject_trial || now()-trial_started>120000)) {
        (void)record_result(FW_FAILED,false);
        /* SDK refuses rollback if it has no valid previous application. */
        esp_ota_mark_app_invalid_rollback_and_reboot();
        trial=false;*result=FW_FAILED;return FW_IDLE;
    }
    int current=atomic_load(&phase);
    if(current==FW_DOWNLOADED && atomic_load(&cancel_requested)) {staged=false;atomic_store(&phase,FW_IDLE);current=FW_IDLE;}
    *result=atomic_load(&outcome);return current;
}
void fw_backend_cancel(void) {
    atomic_store(&cancel_requested,true);
    if(atomic_load(&phase)!=FW_DOWNLOADING) {staged=false;atomic_store(&outcome,FW_INITIAL);atomic_store(&phase,FW_IDLE);record_result(FW_INITIAL,false);}
}
int fw_backend_prepare(void) {
    if(!staged || !candidate || atomic_load(&phase)!=FW_DOWNLOADED)return FW_FAILED;
    const esp_partition_t *running=esp_ota_get_running_partition();
    if(!running || candidate->address==running->address)return FW_FAILED;
    pending=(struct pending){.magic=0x455a4f31,.address=candidate->address,.revision=manifest.revision};
    nvs_handle_t n;if(nvs_open("ezota",NVS_READWRITE,&n)!=ESP_OK)return FW_FAILED;
    esp_err_t rc=nvs_set_blob(n,"pending",&pending,sizeof(pending));
    if(rc==ESP_OK)rc=nvs_set_i32(n,"result",FW_INITIAL);
    if(rc==ESP_OK)rc=nvs_commit(n);
    nvs_close(n);
    if(rc!=ESP_OK)return FW_FAILED;
    if(esp_ota_set_boot_partition(candidate)!=ESP_OK) {record_result(FW_FAILED,true);return FW_FAILED;}
    atomic_store(&phase,FW_UPDATING);return FW_INITIAL;
}
void fw_backend_reboot(void) {esp_restart();}
int fw_backend_confirm(void) {
    if(!trial || reject_trial)return FW_INITIAL;
    if(esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK)return FW_FAILED;
    nvs_handle_t n;if(nvs_open("ezota",NVS_READWRITE,&n)!=ESP_OK)return FW_FAILED;
    esp_err_t rc=nvs_set_u32(n,"minimum",pending.revision);
    if(rc==ESP_OK)rc=nvs_set_i32(n,"result",FW_SUCCESS);
    if(rc==ESP_OK)rc=nvs_erase_key(n,"pending");
    if(rc==ESP_OK)rc=nvs_commit(n);
    nvs_close(n);
    if(rc!=ESP_OK)return FW_FAILED;
    minimum_revision=pending.revision;trial=false;return FW_SUCCESS;
}
