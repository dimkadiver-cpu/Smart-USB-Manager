#pragma once
#include "sdkconfig.h"
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
#include <cstdint>
#include "esp_ota_ops.h"
#include "maintenance.hpp"
#include "ota_upload_policy.hpp"
#include "mbedtls/sha256.h"

namespace smartusb {
// Serialized, isolated P4 adapter. No HTTP route or boot selection. Trusted
// coordinator must supply fresh maintenance facts; not client input.
struct VerifiedOtaImage {
    uint8_t slot=0xff;
    size_t length=0;
    uint8_t sha256[32]{};
};
uint8_t ota_slot_index(const esp_partition_t *p);
const esp_partition_t *ota_partition(uint8_t slot);
bool ota_signed_contract(const esp_partition_t *p);
bool ota_inspect_image(const esp_partition_t *p,size_t expected_length,VerifiedOtaImage &out);
class OtaStage {
public:
    explicit OtaStage(Maintenance &maintenance):maintenance_(maintenance){}
    OtaStage(const OtaStage&)=delete;
    OtaStage& operator=(const OtaStage&)=delete;
    ~OtaStage();
    bool begin(uint32_t token,const MaintenanceFacts &facts,size_t length,uint64_t now);
    bool write(uint32_t token,const MaintenanceFacts &facts,const uint8_t *bytes,size_t n,uint64_t now);
    bool finish(uint32_t token,const MaintenanceFacts &facts,uint64_t now);
    bool cancel(uint32_t token);
    const VerifiedOtaImage *verified() const;
    size_t received() const{return budget_.received();}
private:
    Maintenance &maintenance_;
    UploadBudget budget_;
    esp_ota_handle_t handle_=0;
    const esp_partition_t *target_=nullptr;
    uint32_t token_=0;
    bool open_=false;
    bool hash_open_=false;
    mbedtls_sha256_context hash_{};
    VerifiedOtaImage result_{};
    void clear();
    bool abort_receive();
    bool context(uint32_t token,const MaintenanceFacts &facts) const;
};
}
#endif
