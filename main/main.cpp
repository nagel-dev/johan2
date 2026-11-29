#include <cstring>
#include <algorithm>
#include "esp_timer.h"
#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "mdns.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sendspin/client.h"
#include "sendspin/player_role.h"
#include "sendspin/source_role.h"
#include "network.h"
#include "audio_output.h"
#include "assist_client.h"
#include "mic_diagnostics.h"
#include "runtime_metrics.h"

static const char* TAG = "johan2";

class Persistence : public sendspin::SendspinPersistenceProvider {
public:
    void init() { ESP_ERROR_CHECK(nvs_open("sendspin", NVS_READWRITE, &handle_)); }
    std::optional<std::vector<uint8_t>> load_blob(const std::string& key) override {
        size_t size = 0;
        if (nvs_get_blob(handle_, key.c_str(), nullptr, &size) != ESP_OK) return std::nullopt;
        std::vector<uint8_t> bytes(size);
        if (nvs_get_blob(handle_, key.c_str(), bytes.data(), &size) != ESP_OK) return std::nullopt;
        return bytes;
    }
    bool save_blob(const std::string& key, const uint8_t* data, size_t len) override {
        return nvs_set_blob(handle_, key.c_str(), data, len) == ESP_OK && nvs_commit(handle_) == ESP_OK;
    }
private:
    nvs_handle_t handle_{};
};

class PairingWindow : public sendspin::SendspinClientListener {
public:
    explicit PairingWindow(sendspin::SendspinClient& client) : client_(client) {}
    void on_open_pairing_window() override {
        if (esp_timer_get_time() < 180000000 && !paired_this_boot_) client_.confirm_pairing_window();
        else client_.cancel_pairing_window();
    }
    void on_pairing_succeeded(const std::string&) override { paired_this_boot_ = true; }
private:
    sendspin::SendspinClient& client_;
    bool paired_this_boot_ = false;
};

extern "C" void app_main() {
    // Preserve existing identities: unexpected NVS errors require explicit recovery.
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_LOGI(TAG, "PSRAM available: %u bytes", static_cast<unsigned>(heap_caps_get_total_size(MALLOC_CAP_SPIRAM)));
    static Network network;
    if (!network.start()) return;
    static Persistence persistence;
    persistence.init();
    sendspin::SendspinClientConfig config;
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    char mac_string[18];
    snprintf(mac_string, sizeof(mac_string), "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    config.mac_address = mac_string;
    config.name = CONFIG_JOHAN2_PLAYER_NAME;
    config.product_name = "ESP32-S3 PCM5102A AUX Player";
    config.software_version = "0.3.0";
    config.protocol_task_psram_stack = true;
    config.httpd_psram_stack = true;
    const std::string pairing_code = CONFIG_JOHAN2_SENDSPIN_PAIRING_CODE;
#if CONFIG_SENDSPIN_ENABLE_SOURCE
    const bool intercom = pairing_code.size() == 8 &&
                          pairing_code.find_first_not_of("0123456789") == std::string::npos;
#else
    const bool intercom = false;
#endif
    if (intercom) {
        config.static_pairing_code = pairing_code;
        config.static_pairing_code_locations = {"operator"};
    } else if (!pairing_code.empty()) {
        ESP_LOGE(TAG, "Sendspin microphone requires source support and an eight-digit pairing code");
    }
    static sendspin::SendspinClient client(std::move(config));
    static PairingWindow pairing(client);
    client.set_listener(&pairing);
    sendspin::PlayerRoleConfig player_config;
    player_config.audio_formats = {
        {sendspin::SendspinCodecFormat::FLAC, 2, 48000, 16},
        {sendspin::SendspinCodecFormat::PCM, 2, 48000, 16},
    };
    player_config.psram_stack = true;
    auto& player = client.add_player(std::move(player_config));
    sendspin::SourceRole* microphone = nullptr;
#if CONFIG_SENDSPIN_ENABLE_SOURCE
    if (intercom) {
        sendspin::SourceRoleConfig source_config;
        source_config.sample_rate = 16000;
        source_config.channels = 1;
        source_config.psram_stack = true;
        microphone = &client.add_source(source_config);
    }
#endif
    static AudioOutput audio;
    static AssistClient assist;
    assist.start(audio);
    audio.init(player, &assist, microphone);
    mic_diagnostics::start();
    player.set_listener(&audio);
    client.set_network_provider(&network);
    client.set_persistence_provider(&persistence);
    if (!client.start()) {
        ESP_LOGE(TAG, "Sendspin failed to start");
        return;
    }
    if (!intercom) client.set_unpaired_access_enabled(true);
    ESP_ERROR_CHECK(mdns_init());
    char hostname[32];
    snprintf(hostname, sizeof(hostname), "johan2-%02x%02x%02x", mac[3], mac[4], mac[5]);
    ESP_ERROR_CHECK(mdns_hostname_set(hostname));
    ESP_ERROR_CHECK(mdns_instance_name_set(CONFIG_JOHAN2_PLAYER_NAME));
    mdns_txt_item_t txt[] = {{"path", "/sendspin"}, {"name", CONFIG_JOHAN2_PLAYER_NAME}};
    ESP_ERROR_CHECK(mdns_service_add(nullptr, "_sendspin", "_tcp", 8928, txt, 2));
    ESP_LOGI(TAG, "Firmware 0.3.0; Sendspin v0.9.5");
    ESP_LOGI(TAG, "Player ready: %s; listening on TCP 8928", CONFIG_JOHAN2_PLAYER_NAME);
    int64_t next_connect_us = 0;
    while (true) {
        network.poll();
        audio.poll();
        client.loop();
        const int64_t now = esp_timer_get_time();
        const bool network_ready = network.is_network_ready();
        const bool connected = network_ready && client.is_connected();
#ifdef CONFIG_JOHAN2_DIAGNOSTICS
        // Published independently of the reporter: a stuck main loop stays visible.
        runtime_metrics.sendspin_connected.store(connected);
        runtime_metrics.main_loop_at_us.store(now);
#endif
        if (network_ready && !connected &&
            strlen(CONFIG_JOHAN2_SERVER_URL) && now >= next_connect_us) {
            client.connect_to(CONFIG_JOHAN2_SERVER_URL);
            // Exceeds the library's TCP/upgrade/DNS connect bounds; do not
            // replace a still-pending connection on every main-loop tick.
            next_connect_us = now + 60000000;
        }
        vTaskDelay(std::max(pdMS_TO_TICKS(5), TickType_t{1}));
    }
}
