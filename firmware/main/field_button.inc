// Runtime GPIO0 input, opt-in. ESP timer samples only; commands execute in
// the same HTTP control context as FAT/MSC/SMB. Never enters consultation.
#ifdef CONFIG_SMART_USB_POC_BUTTON
static smartusb::ButtonDebouncer button_debounce;
static std::atomic<bool> button_queued{false};
static std::atomic<bool> button_published{false};
struct ButtonRequest {
    smartusb::ButtonAction action=smartusb::ButtonAction::NONE;
    uint64_t released_ms=0;
    uint32_t context=0;
};
static ButtonRequest button_request;
static bool button_protected_ap(){
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    return secure_button_protected_ap();
#else
    if(!field_ap)return false;
    const char *password=CONFIG_SMART_USB_POC_AP_PASSWORD;
    const size_t n=strlen(password);
    if(n<8||n>63)return false;
    wifi_mode_t mode{};
    wifi_config_t cfg{};
    if(esp_wifi_get_mode(&mode)!=ESP_OK||esp_wifi_get_config(WIFI_IF_AP,&cfg)!=ESP_OK)return false;
    // Never enable an unconfigured or open AP. Preserve the boot-provisioned
    // AP settings, and do not disconnect STA or change any saved credentials.
    const bool protected_ap=cfg.ap.authmode==WIFI_AUTH_WPA2_PSK&&
        strnlen(reinterpret_cast<const char*>(cfg.ap.password),sizeof(cfg.ap.password))==n&&
        memcmp(cfg.ap.password,password,n)==0&&cfg.ap.ssid_len==strlen("SmartUSB-PoC")&&
        memcmp(cfg.ap.ssid,"SmartUSB-PoC",cfg.ap.ssid_len)==0;
    memset(&cfg,0,sizeof(cfg));
    if(!protected_ap)return false;
    if(mode==WIFI_MODE_STA){
        if(esp_wifi_set_mode(WIFI_MODE_APSTA)!=ESP_OK)return false;
    }else if(mode!=WIFI_MODE_AP&&mode!=WIFI_MODE_APSTA)return false;
    esp_netif_ip_info_t info{};
    return esp_netif_get_ip_info(field_ap,&info)==ESP_OK&&info.ip.addr&&esp_netif_is_netif_up(field_ap);
#endif
}
static void field_button_work(void *){
    // Published before queueing, exclusively owned until this callback ends.
    if(!button_published.exchange(false)){button_queued.store(false);return;}
    const ButtonRequest r=button_request;
    const uint64_t now=static_cast<uint64_t>(esp_timer_get_time()/1000);
    if(r.context!=button_context.load()||now<r.released_ms||now-r.released_ms>250){
        button_result="STALE"; // no delayed control command after long I/O
    }else if(r.action==smartusb::ButtonAction::WAKE){
        display_power.activity(now);button_result="WAKE";
    }else if(ownership.busy()||ownership.failed()){
        button_result="BLOCKED";
    }else if(r.action==smartusb::ButtonAction::RETURN_WITHOUT_ARCHIVE){
        const auto result=field_return_command();
        button_result=result==FieldReturn::OK?"RETURNED":result==FieldReturn::ALREADY_USB?"ALREADY_USB":
            result==FieldReturn::FAILED?"RETURN_FAILED":"BLOCKED";
    }else if(r.action==smartusb::ButtonAction::SETUP){
        if(button_protected_ap()){
            // A temporary visual indication only; never stops acquisition.
            // AP shutdown policy belongs to persistent network configuration.
            setup_until_ms=now+60000;
            display_power.activity(now);button_result="SETUP";
        }else button_result="SETUP_UNAVAILABLE";
    }
    refresh_field_led();
    ESP_LOGI(TAG,"Runtime button: %s",button_result);
    button_queued.store(false);
}
static void field_button_sample(void *server){
    const uint64_t now=static_cast<uint64_t>(esp_timer_get_time()/1000);
    const auto action=button_debounce.sample(gpio_get_level(GPIO_NUM_0)==0,now);
    if(action==smartusb::ButtonAction::NONE||button_queued.exchange(true))return;
    button_request={action,now,button_context.load()};
    button_published.store(true);
    if(httpd_queue_work(static_cast<httpd_handle_t>(server),field_button_work,nullptr)!=ESP_OK){
        button_published.store(false);button_queued.store(false);
    }
}
#endif
[[maybe_unused]] static void field_button_start(httpd_handle_t server){
#ifdef CONFIG_SMART_USB_POC_BUTTON
    gpio_config_t c{};
    c.pin_bit_mask=1ULL<<0;c.mode=GPIO_MODE_INPUT;
    c.pull_up_en=GPIO_PULLUP_ENABLE;c.pull_down_en=GPIO_PULLDOWN_DISABLE;c.intr_type=GPIO_INTR_DISABLE;
    if(gpio_config(&c)!=ESP_OK)return;
    esp_timer_create_args_t args{};
    args.callback=field_button_sample;args.arg=server;args.name="runtime_button";
    esp_timer_handle_t handle=nullptr;
    if(esp_timer_create(&args,&handle)!=ESP_OK)return;
    if(esp_timer_start_periodic(handle,10000)!=ESP_OK){esp_timer_delete(handle);return;}
    button_ready.store(true);
#else
    (void)server;
#endif
}
