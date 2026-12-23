#include <nvs_flash.h>

// Arduino 2.0.17 formats the default partition on these two errors before
// setup(). Preserve it for service instead, even if a later open might work.
static bool failed;
extern "C" esp_err_t __real_nvs_flash_init();
extern "C" esp_err_t __wrap_nvs_flash_init() {
    esp_err_t result=__real_nvs_flash_init();
    if (result!=ESP_OK) failed=true;
    if (result==ESP_ERR_NVS_NO_FREE_PAGES || result==ESP_ERR_NVS_NEW_VERSION_FOUND)
        return ESP_FAIL;
    return result;
}
bool nvsStartupFailed() { return failed; }
