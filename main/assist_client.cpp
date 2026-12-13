#include "assist_client.h"
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <cinttypes>
#include <cstdio>
#include <memory>
#include <string>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_heap_caps.h"
#include "audio_output.h"
#include "mic_diagnostics.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char* TAG = "assist";
static constexpr bool kDirectReplies =
#ifdef CONFIG_JOHAN2_TTS_DIRECT
    true;
#else
    false;
#endif
static constexpr bool kEndCue =
#ifdef CONFIG_JOHAN2_LISTENING_CUE
    true;
#else
    false;
#endif
static constexpr bool kStopListener =
#ifdef CONFIG_JOHAN2_STOP_LISTENER
    true;
#else
    false;
#endif

void AssistClient::start(AudioOutput& audio) {
    audio_ = &audio;
    metrics_boot_id_ = esp_random();
    if (!strlen(CONFIG_JOHAN2_HA_TOKEN)) {
        ESP_LOGI(TAG, "Assist disabled: set HA token in local sdkconfig");
        return;
    }
    // Command starts always use the local cue, including builds with direct TTS disabled.
    tts_.init(audio);
    if (!kDirectReplies && !strlen(CONFIG_JOHAN2_HA_REPLY_PLAYER)) {
        ESP_LOGW(TAG, "Spoken replies disabled: enable direct replies or set reply media_player in menuconfig");
    }
    // Never emit WebSocket payloads or authentication data at debug level.
    esp_log_level_set("websocket_client", ESP_LOG_WARN);
    audio_queue_ = xQueueCreate(32, sizeof(Audio)); // At most 512 ms, including bounded send backpressure.
    messages_ = xQueueCreate(32, sizeof(Message));
    ESP_ERROR_CHECK(audio_queue_ && messages_ ? ESP_OK : ESP_ERR_NO_MEM);
    esp_websocket_client_config_t cfg{};
    cfg.uri = CONFIG_JOHAN2_HA_WS_URL;
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.task_name = "ha_ws";
    cfg.task_stack = 6144;
    cfg.buffer_size = 4096;
    cfg.reconnect_timeout_ms = 10000;
    cfg.network_timeout_ms = 2000;
    cfg.enable_close_reconnect = true;
    socket_ = esp_websocket_client_init(&cfg);
    ESP_ERROR_CHECK(socket_ ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_websocket_register_events(socket_, WEBSOCKET_EVENT_ANY, event, this));
    ESP_ERROR_CHECK(xTaskCreate(task, "ha_assist", 8192, this, 3, nullptr) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
}

void AssistClient::submit(const int16_t* samples, size_t count) {
    if (!accepting_.load() || !count || count > SAMPLES) return;
    Audio block{};
    block.count = count;
    memcpy(block.samples, samples, count * sizeof(int16_t));
    if (xQueueSend(audio_queue_, &block, 0) != pdTRUE) {
        runtime_metrics.mic_queue_drops.fetch_add(1);
        // A gap can corrupt a command. Restart the session instead of queuing stale audio.
        accepting_.store(false);
        transport_failed_.store(true);
    }
}

void AssistClient::event(void* context, esp_event_base_t, int32_t id, void* raw) {
    auto& self = *static_cast<AssistClient*>(context);
    Message message{id, nullptr};
    if (id == WEBSOCKET_EVENT_DATA) {
        const auto& data = *static_cast<esp_websocket_event_data_t*>(raw);
        if (data.op_code != 1 && data.op_code != 0) return;
        if (data.op_code == 1 && data.payload_offset == 0) {
            self.received_.clear();
            self.receiving_ = true;
        }
        if (!self.receiving_) return;
        if (data.data_len < 0 || self.received_.size() + data.data_len > 16384) {
            ESP_EARLY_LOGW(TAG, "WS message too large: %d bytes buffered, %d more", (int)self.received_.size(), data.data_len);
            self.receiving_ = false;
            self.transport_failed_.store(true);
            return;
        }
        self.received_.append(data.data_ptr, data.data_len);
        if (!data.fin || data.payload_offset + data.data_len != data.payload_len) return;
        self.receiving_ = false;
        // LLM streaming sends many tiny progress events. Nothing uses them, and a burst can overflow the queue.
        if (self.received_.find("\"intent-progress\"") != std::string::npos) return;
        message.text = strdup(self.received_.c_str());
        if (!message.text) { self.transport_failed_.store(true); return; }
    } else if (id == WEBSOCKET_EVENT_CONNECTED || id == WEBSOCKET_EVENT_DISCONNECTED) {
        if (id == WEBSOCKET_EVENT_DISCONNECTED) ESP_EARLY_LOGW(TAG, "WS disconnected");
        self.accepting_.store(false);
        self.command_active_.store(false);
        self.received_.clear();
        self.receiving_ = false;
    } else {
        return;
    }
    if (xQueueSend(self.messages_, &message, 0) != pdTRUE) {
        ESP_EARLY_LOGW(TAG, "WS message queue full, event %d dropped", (int)id);
        free(message.text);
        self.transport_failed_.store(true);
    }
}

bool AssistClient::send_text(const std::string& text) {
    return esp_websocket_client_send_text(socket_, text.data(), text.size(), pdMS_TO_TICKS(500))
           == static_cast<int>(text.size());
}

void AssistClient::publish_state(const char* state, bool force) {
    const bool changed = strcmp(assist_state_, state) != 0;
    assist_state_ = state;
#ifdef CONFIG_JOHAN2_HOMEDASH_SYNC
    if ((changed || force) && protocol_.authenticated) {
        state_refresh_at_ = esp_timer_get_time() + 15000000;
        if (!send_text(protocol_.state_update(state))) ESP_LOGW(TAG, "State update delayed");
    }
#else
    (void)changed;
    (void)force;
#endif
}

// Spoken "stop"/"cancel" is never forwarded to the conversation agent.
static bool is_stop_phrase(const std::string& text) {
    std::string word;
    for (unsigned char c : text) if (isalnum(c)) word += static_cast<char>(tolower(c));
    static const char* const phrases[] = {"stop", "stopp", "cancel", "annuleer", "annuleren", "laatmaar", "stil"};
    for (const char* phrase : phrases) if (word == phrase) return true;
    return false;
}

// STT hallucination on noise/silence: a bare "Context:" label or the leaked STT prompt is not a command.
static bool is_stt_artifact(const std::string& text) {
    std::string word;
    for (unsigned char c : text) if (isalnum(c)) word += static_cast<char>(tolower(c));
    return word == "context" || word == "contexts" ||
           word.find("smarthomeusertalkingtohomeassistant") != std::string::npos;
}

void AssistClient::cancel_command(bool stop_playback) {
    wake_handoff_ = false;
    followup_ = false;
    followup_deadline_ = 0;
    remote_start_pending_ = false;
    reset_audio();
    if (stop_playback) {
        cancel_local_announcement();
        if (playback_.speech()) tts_.cancel();
    }
    if (protocol_.stop_running && !send_text(protocol_.cancel_stop())) transport_failed_.store(true);
    if (protocol_.running && !send_text(protocol_.cancel_run())) transport_failed_.store(true);
    retry_at_ = 0;
    publish_state("idle");
}

void AssistClient::reset_audio(bool preserve_end_cue) {
#if CONFIG_JOHAN2_COMMAND_ENDPOINT
    endpoint_.reset();
    endpoint_run_ = -1;
#endif
    cue_.cancel(preserve_end_cue);
    if (cue_.playing && (!preserve_end_cue || !cue_.playing_end)) tts_.cancel();
    if (!preserve_end_cue) deferred_reply_.clear();
#if CONFIG_JOHAN2_WAKE_VAD
    if (wake_gating_ && wake_gate_.seen_frames)
        ESP_LOGI(TAG, "Wake VAD: sent %" PRIu32 "/%" PRIu32 " frames", wake_gate_.sent_frames, wake_gate_.seen_frames);
    wake_gate_reset(&wake_gate_);
    wake_gating_ = false;
#endif
    accepting_.store(false);
    command_active_.store(false);
    xQueueReset(audio_queue_);
}

void AssistClient::request_listening_cue(bool ending) {
    if (ending && (!kEndCue || !protocol_.end_cue_enabled)) return;
    if (!cue_.request(protocol_.run_id, esp_timer_get_time(), wake_tail_until_, ending)) return;
    // Mute music before scheduling playback, including the first wake event.
    if (!ending) command_active_.store(true);
    xQueueReset(audio_queue_);
}

bool AssistClient::background_speech_ready(int64_t now) const {
    return !protocol_.command_active && !protocol_.announcement_pending &&
           !remote_start_pending_ && !wake_handoff_ && !playback_.speech() &&
           deferred_reply_.empty() && !cue_.blocked(now);
}

bool AssistClient::start_playback(PlaybackJob::Kind kind, int64_t deadline, const std::string& url) {
    if (playback_.active() || kind == PlaybackJob::Kind::None) return false;
    const bool cue = kind == PlaybackJob::Kind::StartCue || kind == PlaybackJob::Kind::EndCue;
    if (!(cue ? tts_.start_listening_cue(kind == PlaybackJob::Kind::EndCue) : tts_.start(url))) return false;
    playback_.begin(kind, deadline);
    return true;
}

void AssistClient::forward_to_player() {
    const auto request = protocol_.announcement(CONFIG_JOHAN2_HA_REPLY_PLAYER, CONFIG_JOHAN2_HA_WS_URL);
    if (request.empty()) {
        ESP_LOGW(TAG, "Cannot route spoken reply; check reply player and HA TTS output");
    } else {
        announcement_deadline_ = esp_timer_get_time() + 90000000;
        ESP_LOGI(TAG, "Sending spoken reply to Music Assistant player");
        if (!send_text(request)) transport_failed_.store(true);
    }
}

void AssistClient::report_local_announcement(const std::string& token, const char* state) {
    if (protocol_.authenticated && esp_websocket_client_is_connected(socket_) &&
        !send_text(protocol_.local_announcement_status(token, state)))
        ESP_LOGW(TAG, "Local announcement status could not be sent");
}

void AssistClient::finish_local_announcement(bool success) {
    report_local_announcement(local_announcement_token_, success ? "done" : "error");
    ESP_LOGI(TAG, "Local announcement %s", success ? "finished" : "failed or cancelled");
    local_announcement_url_.clear();
    local_announcement_token_.clear();
}

void AssistClient::cancel_local_announcement() {
    if (local_announcement_token_.empty()) return;
    if (playback_.is(PlaybackJob::Kind::Announcement)) {
        playback_.cancelled = true;
        tts_.cancel();
    } else {
        finish_local_announcement(false);
    }
}

// Shows what Assist heard or answered on HomeDash (via its proxy). Best effort, off the websocket task.
struct HomeDashPost { std::string path; std::string text; };

static void perform_homedash_post(void* context) {
    std::unique_ptr<HomeDashPost> post(static_cast<HomeDashPost*>(context));
    std::string url = CONFIG_JOHAN2_HOMEDASH_TRANSCRIPT_URL;
    const auto slash = url.rfind('/');
    if (slash == std::string::npos) return;
    url.resize(slash + 1);
    url += post->path;
    esp_http_client_config_t config{};
    config.url = url.c_str();
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = 3000;
    if (auto client = esp_http_client_init(&config)) {
        esp_http_client_set_header(client, "Content-Type", "text/plain; charset=utf-8");
        esp_http_client_set_post_field(client, post->text.c_str(), post->text.size());
        if (esp_http_client_perform(client) != ESP_OK) ESP_LOGW(TAG, "Could not send %s to HomeDash", post->path.c_str());
        esp_http_client_cleanup(client);
    }
}

static void post_homedash_text(void* context) {
    // Self-deletion does not unwind C++ objects. Return from the owning scope
    // first so the post, its strings and the URL are freed on every exit path.
    perform_homedash_post(context);
    vTaskDelete(nullptr);
}

static void send_to_homedash(const char* path, const std::string& text) {
    if (!CONFIG_JOHAN2_HOMEDASH_TRANSCRIPT_URL[0] || text.empty()) return;
    auto* post = new HomeDashPost{path, text};
    if (xTaskCreate(post_homedash_text, "hd_post", 4096, post, 3, nullptr) != pdPASS) delete post;
}

void AssistClient::task(void* context) { static_cast<AssistClient*>(context)->run(); }

bool AssistClient::send_audio(const int16_t* samples, size_t count) {
    uint8_t packet[1 + SAMPLES * 2];
    packet[0] = protocol_.active_handler();
    for (size_t i = 0; i < count; ++i) {
        const uint16_t sample = static_cast<uint16_t>(samples[i]);
        packet[1 + i * 2] = sample & 0xff;
        packet[2 + i * 2] = sample >> 8;
    }
    const int length = 1 + count * 2;
    const int sent = esp_websocket_client_send_bin(socket_, reinterpret_cast<char*>(packet), length,
                                                   pdMS_TO_TICKS(250));
    if (sent != length) ESP_LOGW(TAG, "Microphone transport write failed: %d/%d bytes", sent, length);
    return sent == length;
}

bool AssistClient::send_capture_audio(const int16_t* samples, size_t count) {
    if (!send_audio(samples, count)) return false;
#if CONFIG_JOHAN2_COMMAND_ENDPOINT
    if (protocol_.command_audio_active() && strcmp(assist_state_, "listening") == 0) {
        if (endpoint_run_ != protocol_.run_id) {
            endpoint_.reset();
            endpoint_run_ = protocol_.run_id;
        }
        if (endpoint_.feed(samples, count, protocol_.speech_started)) {
            // A handler-only binary frame ends audio, but keeps the pipeline subscribed.
            if (!send_audio(nullptr, 0)) return false;
            if (!protocol_.finish_command_audio()) {
                ESP_LOGE(TAG, "Cannot finish command audio: routing state changed");
                return false;
            }
            accepting_.store(protocol_.any_streaming());
            command_active_.store(protocol_.music_muted);
            xQueueReset(audio_queue_);
            request_listening_cue(true);
            run_deadline_ = esp_timer_get_time() + 120000000;
            publish_state("processing");
            ESP_LOGI(TAG, "Command audio ended: 2000 ms below 50%% of maximum 100 ms RMS");
        }
    }
#endif
    return true;
}

#if CONFIG_JOHAN2_WAKE_VAD
static bool wake_speech(void* context, int16_t* frame) {
    return vad_process(static_cast<vad_handle_t>(context), frame, 16000, 10) == VAD_SPEECH;
}
#endif

void AssistClient::run() {
#if CONFIG_JOHAN2_WAKE_VAD
    wake_vad_ = vad_create(VAD_MODE_0);
    if (!wake_vad_) ESP_LOGW(TAG, "Wake VAD unavailable; streaming continuously");
#endif
    ESP_ERROR_CHECK(esp_websocket_client_start(socket_));
    while (true) {
        // Publish only demand across tasks; protocol state remains Assist-task-owned.
        const bool passive_owner =
#ifdef CONFIG_JOHAN2_HOMEDASH_SYNC
            protocol_.owns_voice;
#else
            true;
#endif
        microphone_needed_.store(protocol_.microphone_needed(passive_owner,
            remote_start_pending_ || followup_ || wake_handoff_));
        const bool failed = transport_failed_.exchange(false);
        if (failed ||
            (protocol_.running && esp_timer_get_time() >= run_deadline_) ||
            (protocol_.announcement_pending && esp_timer_get_time() >= announcement_deadline_)) {
            ESP_LOGW(TAG, "Restarting Assist: %s (state %s)",
                     failed ? "transport failure" : "pipeline/playback timeout", assist_state_);
            runtime_metrics.assist_restarts.fetch_add(1);
            publish_state("error");
            cancel_local_announcement();
            reset_audio();
            // Must be called outside the WebSocket callback/task.
            esp_websocket_client_stop(socket_);
            protocol_.reset();
            audio_->set_intercom_armed(false);
            remote_start_pending_ = followup_ = wake_handoff_ = false;
            followup_deadline_ = 0;
            Message stale;
            while (xQueueReceive(messages_, &stale, 0) == pdTRUE) free(stale.text);
            vTaskDelay(pdMS_TO_TICKS(2000));
            ESP_ERROR_CHECK(esp_websocket_client_start(socket_));
        }
        Message message;
        if (xQueueReceive(messages_, &message, pdMS_TO_TICKS(10)) == pdTRUE) {
            if (message.type == WEBSOCKET_EVENT_CONNECTED || message.type == WEBSOCKET_EVENT_DISCONNECTED) {
                cancel_local_announcement();
                reset_audio();
                protocol_.reset();
                audio_->set_intercom_armed(false);
                remote_start_pending_ = followup_ = wake_handoff_ = false;
                followup_deadline_ = 0;
                publish_state("offline");
                ESP_LOGI(TAG, "%s", message.type == WEBSOCKET_EVENT_CONNECTED ? "HA connected" : "HA disconnected");
            } else if (message.text) {
                const bool was_streaming = protocol_.any_streaming();
                const bool was_command_capture = protocol_.command_active && protocol_.streaming;
                const bool was_intercom_armed = protocol_.intercom_armed;
                const auto result = protocol_.receive(message.text);
                if (was_intercom_armed != protocol_.intercom_armed)
                    audio_->set_intercom_armed(protocol_.intercom_armed);
                free(message.text);
                if (!protocol_.wake_word_enabled && protocol_.waiting_for_wake()) {
                    cancel_command(false);
                }
                if (protocol_.last_event() == "run-start" && !followup_ &&
                    strcmp(assist_state_, "starting") != 0)
                    run_deadline_ = esp_timer_get_time() + 310000000;
                if (protocol_.running && result != AssistProtocol::Event::Authenticate && !protocol_.last_event().empty() &&
                    protocol_.last_event() != "intent-progress")
                    ESP_LOGI(TAG, "run event %s", protocol_.last_event().c_str());
                if (result == AssistProtocol::Event::Authenticate) {
                    JsonDocument auth;
                    auth["type"] = "auth";
                    auth["access_token"] = CONFIG_JOHAN2_HA_TOKEN;
                    std::string payload;
                    serializeJson(auth, payload);
                    if (!send_text(payload)) transport_failed_.store(true);
                    std::fill(payload.begin(), payload.end(), '\0');
                } else if (result == AssistProtocol::Event::Ready) {
                    ESP_LOGI(TAG, "HA authenticated");
                    if (!startup_requested_) {
                        startup_requested_ = true;
                        if (!send_text(protocol_.startup_speech(CONFIG_JOHAN2_HA_PIPELINE)))
                            ESP_LOGW(TAG, "Could not request startup speech");
                    }
                    retry_at_ = 0;
                    wifi_report_at_ = 0;
                    diagnostics_report_at_ = 0;
                    if (CONFIG_JOHAN2_SENDSPIN_PAIRING_CODE[0] && !send_text(protocol_.subscribe_intercom()))
                        ESP_LOGW(TAG, "Could not subscribe to the intercom control");
                    if (kDirectReplies && !send_text(protocol_.subscribe_announcements())) transport_failed_.store(true);
                    if (!send_text(protocol_.subscribe_control())) transport_failed_.store(true);
#ifdef CONFIG_JOHAN2_HOMEDASH_SYNC
                    if (!send_text(protocol_.pipeline_update(CONFIG_JOHAN2_HA_PIPELINE))) ESP_LOGW(TAG, "Pipeline report delayed");
#endif
                    publish_state(remote_start_pending_ ? "starting" : "idle", true);
                } else if (result == AssistProtocol::Event::AuthInvalid) {
                    ESP_LOGE(TAG, "HA token rejected; update local sdkconfig and rebuild");
                    cancel_local_announcement();
                    reset_audio();
                    esp_websocket_client_stop(socket_);
                    vTaskDelete(nullptr);
                    return;
                } else if (result == AssistProtocol::Event::SyncError) {
                    ESP_LOGW(TAG, "HomeDash sync rejected; check HA helpers and device permissions");
                } else if (result == AssistProtocol::Event::WifiError) {
                    ESP_LOGW(TAG, "Wi-Fi sensor report rejected; check script.johan2_wifi_report and HA permissions");
                } else if (result == AssistProtocol::Event::DiagnosticsError) {
                    ESP_LOGW(TAG, "Diagnostics report rejected; check script.johan2_diagnostics_report and HA permissions");
                } else if (result == AssistProtocol::Event::LocalAnnouncementError) {
                    ESP_LOGW(TAG, "Local announcement rejected; check HA bridge, helpers, URL and permissions");
                } else if (result == AssistProtocol::Event::LocalAnnouncementStop) {
                    cancel_local_announcement();
                } else if (result == AssistProtocol::Event::LocalAnnouncement) {
                    const auto& token = protocol_.local_announcement_token();
                    if (!local_announcement_token_.empty()) {
                        ESP_LOGW(TAG, "Local announcement rejected: another notification is pending");
                        report_local_announcement(token, "error");
                    } else {
                        local_announcement_url_ = protocol_.local_announcement_url();
                        local_announcement_token_ = token;
                        local_announcement_deadline_ = esp_timer_get_time() + 85000000;
                        report_local_announcement(token, "queued");
                    }
                } else if (result == AssistProtocol::Event::OwnerChanged) {
#ifdef CONFIG_JOHAN2_HOMEDASH_SYNC
                    ESP_LOGI(TAG, "Voice ownership %s", protocol_.owns_voice ? "granted" : "revoked");
                    if (!protocol_.owns_voice) cancel_command(true);
#endif
                } else if (result == AssistProtocol::Event::RemoteStart) {
#ifdef CONFIG_JOHAN2_HOMEDASH_SYNC
                    if (!protocol_.owns_voice) continue;
#endif
                    // HA cancels an Assist run through its normal subscription API.
                    // Keep the authenticated socket, avoiding reconnect latency.
                    // Pressing start while processing/speaking interrupts that work (barge-in).
                    if (!remote_start_pending_ && strcmp(assist_state_, "starting") != 0 &&
                        strcmp(assist_state_, "listening") != 0 && !protocol_.announcement_pending) {
                        followup_ = false;
                        followup_deadline_ = 0;
                        followup_used_ = false;
                        followup_count_ = 0;
                        remote_start_pending_ = true;
                        reset_audio();
                        cancel_local_announcement();
                        if (playback_.speech()) tts_.cancel();
                        if (protocol_.stop_running && !send_text(protocol_.cancel_stop())) transport_failed_.store(true);
                        if (protocol_.running && !send_text(protocol_.cancel_run())) transport_failed_.store(true);
                        retry_at_ = 0;
                        publish_state("starting");
                        ESP_LOGI(TAG, "Remote wake requested");
                    }
                } else if (result == AssistProtocol::Event::RemoteCancel) {
                    if (protocol_.command_active || remote_start_pending_ || strcmp(assist_state_, "starting") == 0 ||
                        playback_.speech() || !local_announcement_token_.empty()) {
                        const bool was_listening = protocol_.command_active && protocol_.streaming;
                        ESP_LOGI(TAG, "Cancelled by button");
                        cancel_command(true);
                        if (was_listening) request_listening_cue(true);
                    } else {
                        publish_state("idle", true);
                    }
                } else if (result == AssistProtocol::Event::Wake) {
                    wake_at_ = conversation_last_ = esp_timer_get_time();
                    followup_used_ = false;
                    followup_count_ = 0;
                    // HA has already entered STT on the wake run. Its buffered audio
                    // and warmed VAD cannot be removed by dropping future PCM here.
                    // Cancel it and start clean STT while the tail/cue gate is closed.
                    reset_audio();
                    if (!send_text(protocol_.cancel_run())) transport_failed_.store(true);
                    wake_handoff_ = remote_start_pending_ = true;
                    retry_at_ = 0;
                    wake_tail_until_ = wake_at_ + kWakeTailUs;
                    request_listening_cue();
                    ESP_LOGI(TAG, "Wake word detected; starting fresh command capture");
                    publish_state("starting");
                } else if (result == AssistProtocol::Event::Listening) {
                    const bool handoff = wake_handoff_;
                    if (handoff) cue_.rebind_start(protocol_.run_id);
                    else request_listening_cue();
                    wake_handoff_ = false;
                    if (!wake_at_ || (!handoff && strcmp(assist_state_, "starting") == 0))
                        wake_at_ = conversation_last_ = esp_timer_get_time();
                    if (followup_) followup_deadline_ = esp_timer_get_time() + kFollowupUs;
                    run_deadline_ = esp_timer_get_time() + 45000000;
                    publish_state("listening");
                } else if (result == AssistProtocol::Event::Processing) {
                    request_listening_cue(true);
                    run_deadline_ = esp_timer_get_time() + 120000000;
                    publish_state("processing");
                } else if (result == AssistProtocol::Event::Transcript) {
                    run_deadline_ = esp_timer_get_time() + 120000000;
                    publish_state("processing");
                    ESP_LOGI(TAG, "Heard: %s", protocol_.transcript().c_str());
                    if (is_stop_phrase(protocol_.transcript())) {
                        ESP_LOGI(TAG, "Cancelled by voice");
                        cancel_command(false);
                        request_listening_cue(true);
                        command_active_.store(false);
                        continue;
                    }
                    if (is_stt_artifact(protocol_.transcript())) {
                        ESP_LOGW(TAG, "Ignored STT artifact");
                        cancel_command(false);
                        request_listening_cue(true);
                        continue;
                    }
                    request_listening_cue(true);
                    send_to_homedash("transcript", protocol_.transcript());
                } else if (result == AssistProtocol::Event::StopTranscript) {
                    ESP_LOGI(TAG, "Heard while busy: %s", protocol_.stop_transcript().c_str());
                    if (is_stop_phrase(protocol_.stop_transcript())) {
                        ESP_LOGI(TAG, "Cancelled by voice while busy");
                        cancel_command(true);
                    }
                } else if (result == AssistProtocol::Event::StartupSpeechReady) {
                    startup_url_ = protocol_.startup_speech_url(CONFIG_JOHAN2_HA_WS_URL);
                    startup_deadline_ = esp_timer_get_time() + 30000000;
                } else if (result == AssistProtocol::Event::StartupSpeechFailed) {
                    ESP_LOGW(TAG, "Could not generate startup speech");
                } else if (result == AssistProtocol::Event::SpeechReady) {
                    // Unduck before Sendspin receives the answer audio. HA/MA manages
                    // announcement playback and restoration of the music queue.
                    publish_state("speaking");
                    speech_at_ = esp_timer_get_time();
                    ESP_LOGI(TAG, "Reply audio ready %lld ms after wake word", (long long)((speech_at_ - wake_at_) / 1000));
                    send_to_homedash("response", protocol_.reply_text());
                    reset_audio(true);
                    const std::string url = kDirectReplies ? protocol_.reply_url(CONFIG_JOHAN2_HA_WS_URL) : std::string{};
                    if (!url.empty() && (cue_.playing || cue_.pending)) {
                        deferred_reply_ = url; // Finish the low end cue before starting a reply.
                        announcement_deadline_ = esp_timer_get_time() + 90000000;
                    } else if (!url.empty() &&
                               start_playback(PlaybackJob::Kind::Reply, esp_timer_get_time() + 90000000, url)) {
                        ESP_LOGI(TAG, "Playing spoken reply on this device");
                    } else {
                        forward_to_player();
                    }
                } else if (result == AssistProtocol::Event::PlaybackAccepted ||
                           result == AssistProtocol::Event::PlaybackFailed) {
                    const bool success = result == AssistProtocol::Event::PlaybackAccepted;
                    ESP_LOGI(TAG, "Reply playback request %s %lld ms after audio ready", success ? "accepted" : "rejected",
                             (long long)((esp_timer_get_time() - speech_at_) / 1000));
                    retry_at_ = esp_timer_get_time() + (success ? 1500000 : 10000000);
                    publish_state(success ? "idle" : "error");
                } else if (result == AssistProtocol::Event::Error || result == AssistProtocol::Event::Finished ||
                           result == AssistProtocol::Event::Silent) {
                    wake_handoff_ = false;
                    const bool failed = result == AssistProtocol::Event::Error;
                    // The action already ran; skip the pipeline's remaining TTS of the empty reply.
                    if (result == AssistProtocol::Event::Silent && !send_text(protocol_.cancel_run())) transport_failed_.store(true);
                    const bool was_followup = followup_;
                    followup_ = false;
                    followup_deadline_ = 0;
                    if (followup_count_ < 3 && protocol_.wants_followup(was_followup, followup_used_)) {
                        ++followup_count_;
                        // Let the user repeat the command without the wake word.
                        followup_used_ = followup_ = remote_start_pending_ = true;
                        reset_audio(!failed);
                        retry_at_ = esp_timer_get_time() + 200000;
                        publish_state("starting");
                        ESP_LOGI(TAG, "%s; listening again without wake word",
                                 protocol_.continue_conversation ? "Agent expects an answer" : "Command unclear");
                    } else if (protocol_.unclear && was_followup) {
                        // No clear follow-up either: stay quiet and rearm the wake word.
                        if (!playback_.speech() && deferred_reply_.empty() && !protocol_.announcement_pending) publish_state("idle");
                        reset_audio(!failed);
                        retry_at_ = std::max(retry_at_, esp_timer_get_time() + 250000);
                    } else {
                        if (!playback_.speech() && deferred_reply_.empty() && !protocol_.announcement_pending)
                            publish_state(failed ? "error" : "idle");
                        reset_audio(!failed);
                        retry_at_ = std::max(retry_at_, esp_timer_get_time() + (failed ? 10000000 : 250000));
                        if (failed) ESP_LOGW(TAG, "Assist run failed: %s", protocol_.error_code().c_str());
                        if (!protocol_.unclear) followup_used_ = false;
                    }
                    if (was_command_capture) request_listening_cue(true);
                }
                const bool streaming = protocol_.any_streaming();
                if (!was_streaming && streaming) {
#if CONFIG_JOHAN2_WAKE_VAD
                    wake_gate_reset(&wake_gate_);
                    wake_gating_ = false;
#endif
                    xQueueReset(audio_queue_);
                    accepting_.store(true);
                } else if (was_streaming && !streaming) {
                    accepting_.store(false);
                    xQueueReset(audio_queue_);
                } else if (protocol_.stop_streaming && !transport_failed_.load()) {
                    accepting_.store(true); // reset_audio() above must not silence the stop listener
                }
                command_active_.store(protocol_.music_muted || wake_handoff_);
            }
        }
        const int64_t now = esp_timer_get_time();
#ifdef CONFIG_JOHAN2_DIAGNOSTICS
        if (protocol_.authenticated && now >= diagnostics_report_at_) {
            diagnostics_report_at_ = now + 10'000'000LL;
            RuntimeSnapshot snapshot;
            snapshot.boot_id = metrics_boot_id_;
            snapshot.uptime_s = static_cast<uint32_t>(now / 1000000);
            constexpr uint32_t heap_caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
            snapshot.internal_heap_bytes = heap_caps_get_free_size(heap_caps);
            snapshot.min_internal_heap_bytes = heap_caps_get_minimum_free_size(heap_caps);
            snapshot.main_loop_age_ms = metric_age_ms(now, runtime_metrics.main_loop_at_us.load());
            snapshot.sendspin_connected = runtime_metrics.sendspin_connected.load();
            snapshot.stream_active = audio_ && audio_->stream_active();
            snapshot.pcm_age_ms = audio_ ? metric_age_ms(now, audio_->last_pcm_write_us()) : -1;
            snapshot.pcm_gaps = runtime_metrics.pcm_gaps.load();
            snapshot.i2s_errors = runtime_metrics.i2s_errors.load();
            snapshot.assist_restarts = runtime_metrics.assist_restarts.load();
            snapshot.mic_queue_drops = runtime_metrics.mic_queue_drops.load();
            snapshot.mic_overruns = runtime_metrics.mic_overruns.load();
            snapshot.wifi_disconnects = runtime_metrics.wifi_disconnects.load();
            if (!send_text(protocol_.diagnostics_report(snapshot))) ESP_LOGW(TAG, "Diagnostics report delayed");
        }
#endif
#ifdef CONFIG_JOHAN2_WIFI_SENSOR
        if (protocol_.authenticated && now >= wifi_report_at_) {
            wifi_report_at_ = now + 10'000'000LL;
            wifi_ap_record_t ap{};
            const esp_err_t err = esp_wifi_sta_get_ap_info(&ap);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "Wi-Fi sensor read failed: %s", esp_err_to_name(err));
            } else if (!send_text(protocol_.wifi_report(ap.rssi))) {
                ESP_LOGW(TAG, "Wi-Fi sensor report delayed");
            }
        }
#endif
#ifdef CONFIG_JOHAN2_HOMEDASH_SYNC
        // HA helpers may finish loading after socket authentication or be reloaded.
        // Reassert the device-owned state so a missed initial update self-heals.
        if (protocol_.authenticated && now >= state_refresh_at_) {
            publish_state(assist_state_, true);
            if (!send_text(protocol_.pipeline_update(CONFIG_JOHAN2_HA_PIPELINE))) ESP_LOGW(TAG, "Pipeline report delayed");
        }
        if (protocol_.authenticated && now >= heartbeat_at_) {
            heartbeat_at_ = now + 5000000;
            if (!send_text(protocol_.heartbeat())) ESP_LOGW(TAG, "Heartbeat delayed");
        }
#endif
        if (followup_deadline_ && protocol_.speech_started && !followup_speech_seen_) {
            followup_speech_seen_ = true;
            // VAD can fire on noise: bound recognition as well as initial silence.
            followup_deadline_ = now + 15000000;
        }
        if (followup_deadline_ && !protocol_.transcript().empty()) followup_deadline_ = 0;
        if (followup_deadline_ && now >= followup_deadline_) {
            ESP_LOGI(TAG, "No follow-up speech; back to wake word");
            cancel_command(false);
            request_listening_cue(true);
        }
        if (playback_.active()) {
            const auto result = tts_.poll();
            if (result != TtsPlayer::None) {
                const PlaybackJob completed = playback_;
                playback_.clear();
                if (!completed.speech()) {
                    cue_.finished(esp_timer_get_time());
                    xQueueReset(audio_queue_);
                    if (result == TtsPlayer::Failed) {
                        ESP_LOGW(TAG, "Listening %s cue playback failed",
                                 completed.is(PlaybackJob::Kind::StartCue) ? "start" : "end");
                        if (completed.is(PlaybackJob::Kind::StartCue) &&
                            (wake_handoff_ || (protocol_.command_active && protocol_.streaming))) {
                            cancel_command(false);
                            retry_at_ = now + 1000000;
                            publish_state("error");
                        }
                    }
                } else {
                    const bool startup = completed.is(PlaybackJob::Kind::Startup);
                    const bool local = completed.is(PlaybackJob::Kind::Announcement);
                    const bool success = result == TtsPlayer::Ok && !completed.timed_out && !completed.cancelled;
                    // A fallback to the reply player is still coming, so this is not an error yet.
                    const bool falling_back = completed.is(PlaybackJob::Kind::Reply) && !completed.timed_out &&
                                              result == TtsPlayer::Unsupported && strlen(CONFIG_JOHAN2_HA_REPLY_PLAYER);
                    const bool cancelled = result == TtsPlayer::Cancelled && !completed.timed_out;
                    if (!remote_start_pending_) publish_state(success || cancelled ? "idle" : falling_back ? "speaking" : "error");
                    if (startup) {
                        ESP_LOGI(TAG, "Startup speech %s", success ? "played" : "failed or cancelled");
                    } else if (local) {
                        finish_local_announcement(success);
                    } else {
                        ESP_LOGI(TAG, "Direct reply %s %lld ms after audio ready", success ? "played" : cancelled ? "cancelled" : "failed",
                                 (long long)((now - speech_at_) / 1000));
                        if (falling_back) forward_to_player();
                    }
                    retry_at_ = std::max(retry_at_, now + (local ? 80000 : 1000000));
                }
            } else if (playback_.speech() && !playback_.timed_out && now >= playback_.deadline) {
                // Keep ownership of the shared task until it reports completion.
                playback_.timed_out = true;
                tts_.cancel();
                ESP_LOGW(TAG, "Direct playback timed out");
                publish_state("error");
            }
        }
        if (cue_.pending && !cue_.playing) {
            if (!cue_.pending_end && !wake_handoff_ && (!protocol_.command_active || !protocol_.streaming)) {
                cue_.pending = false; // The command was already retired.
            } else if (now >= cue_.wait_until) {
                if (cue_.pending_end) {
                    ESP_LOGW(TAG, "Listening end cue skipped: playback task busy");
                    cue_.pending = false;
                } else {
                    ESP_LOGW(TAG, "Command cancelled: start cue playback task busy");
                    cancel_command(false);
                    retry_at_ = now + 1000000;
                    publish_state("error");
                }
            } else if (now >= cue_.not_before &&
                       start_playback(cue_.pending_end ? PlaybackJob::Kind::EndCue : PlaybackJob::Kind::StartCue, 0)) {
                cue_.started();
                ESP_LOGI(TAG, "Listening %s cue started", cue_.playing_end ? "end" : "start");
            }
        }
        if (!deferred_reply_.empty() && !cue_.playing && !cue_.pending) {
            if (start_playback(PlaybackJob::Kind::Reply, now + 90000000, deferred_reply_)) {
                deferred_reply_.clear();
                ESP_LOGI(TAG, "Playing spoken reply after listening end cue");
            } else if (now >= announcement_deadline_) {
                deferred_reply_.clear();
                forward_to_player();
            }
        }
        if (!local_announcement_token_.empty() && !playback_.is(PlaybackJob::Kind::Announcement)) {
            if (now >= local_announcement_deadline_) {
                ESP_LOGW(TAG, "Local announcement expired while waiting for voice playback");
                finish_local_announcement(false);
            } else if (background_speech_ready(now)) {
                // Stop wake monitoring, not the Sendspin stream or its music queue.
                if (protocol_.running && !send_text(protocol_.cancel_run())) transport_failed_.store(true);
                if (protocol_.stop_running && !send_text(protocol_.cancel_stop())) transport_failed_.store(true);
                reset_audio();
                if (!transport_failed_.load() &&
                    start_playback(PlaybackJob::Kind::Announcement, local_announcement_deadline_, local_announcement_url_)) {
                    report_local_announcement(local_announcement_token_, "playing");
                    publish_state("speaking");
                    ESP_LOGI(TAG, "Playing local announcement over music");
                }
            }
        }
        if (!startup_url_.empty()) {
            if (now >= startup_deadline_) {
                startup_url_.clear();
                ESP_LOGW(TAG, "Startup speech expired while waiting for playback");
            } else if (protocol_.authenticated && local_announcement_token_.empty() && background_speech_ready(now)) {
                if (protocol_.running && !send_text(protocol_.cancel_run())) transport_failed_.store(true);
                if (protocol_.stop_running && !send_text(protocol_.cancel_stop())) transport_failed_.store(true);
                reset_audio();
                if (!transport_failed_.load() &&
                    start_playback(PlaybackJob::Kind::Startup, now + 30000000, startup_url_)) {
                    startup_url_.clear();
                    publish_state("speaking");
                }
            }
        }
        // Keep a short "stop" listener alive while the answer is processed or spoken.
        const bool busy = kStopListener && protocol_.authenticated && !protocol_.announcement_pending &&
                          ((protocol_.running && !protocol_.streaming && strcmp(assist_state_, "processing") == 0) ||
                           (playback_.speech() && !playback_.is(PlaybackJob::Kind::Announcement)));
        if (busy && !protocol_.stop_running && now >= stop_retry_at_) {
            stop_retry_at_ = now + 300000;
            if (!send_text(protocol_.begin_stop(CONFIG_JOHAN2_HA_PIPELINE))) transport_failed_.store(true);
        } else if (!busy && protocol_.stop_running) {
            if (!send_text(protocol_.cancel_stop())) transport_failed_.store(true);
            if (!protocol_.streaming) { accepting_.store(false); xQueueReset(audio_queue_); }
        }
        const bool voice_allowed =
#ifdef CONFIG_JOHAN2_HOMEDASH_SYNC
            protocol_.owns_voice;
#else
            true;
#endif
        if (voice_allowed && protocol_.authenticated && !protocol_.running && !protocol_.announcement_pending &&
            (remote_start_pending_ || protocol_.passive_wake_allowed()) &&
            !playback_.speech() && (local_announcement_token_.empty() || remote_start_pending_ || wake_handoff_) && deferred_reply_.empty() &&
            (!cue_.blocked(now) || wake_handoff_) && now >= retry_at_) {
            // The wake handoff must initialize STT before the readiness cue ends.
            // Its audio/cue state was already reset when the wake run was cancelled.
            if (!wake_handoff_) reset_audio();
            // A pipeline that never starts must not leave the UI on "starting" for five minutes.
            run_deadline_ = now + 10000000;
            followup_speech_seen_ = false;
            // Reuse one conversation so the agent keeps context across turns; start a
            // new one after a long idle gap.
            if (conversation_id_[0] == '\0' || now - conversation_last_ > kConversationIdleUs) {
                snprintf(conversation_id_, sizeof(conversation_id_), "johan2-%08" PRIx32 "%08" PRIx32,
                         esp_random(), esp_random());
            }
            if (!send_text(protocol_.begin(CONFIG_JOHAN2_HA_PIPELINE, (kDirectReplies || strlen(CONFIG_JOHAN2_HA_REPLY_PLAYER) > 0),
                                           conversation_id_, remote_start_pending_))) transport_failed_.store(true);
            if (remote_start_pending_ && !wake_handoff_) wake_at_ = conversation_last_ = now;
            remote_start_pending_ = false;
        }
        // Drain a small batch, then return to control events so stt-end stops promptly.
        Audio block;
        for (int n = 0; n < 4 && accepting_.load() && xQueueReceive(audio_queue_, &block, 0) == pdTRUE; ++n) {
            // Keep the wake word's own tail out of STT, where VAD would take it for the command.
            const int64_t capture_now = esp_timer_get_time();
            if (capture_now < wake_tail_until_ || cue_.blocked(capture_now)) continue;
#if CONFIG_JOHAN2_WAKE_VAD
            if (wake_vad_ && protocol_.gate_wake_audio()) {
                wake_gating_ = true;
                if (!wake_gate_feed(&wake_gate_, block.samples, block.count, wake_speech, wake_vad_)) {
                    transport_failed_.store(true);
                    break;
                }
                Audio gated{};
                while ((gated.count = wake_gate_take(&wake_gate_, gated.samples, SAMPLES)) != 0) {
                    if (!send_audio(gated.samples, gated.count)) { transport_failed_.store(true); break; }
                }
                if (transport_failed_.load()) break;
                continue;
            }
            if (wake_gating_) {
                ESP_LOGI(TAG, "Wake VAD: sent %" PRIu32 "/%" PRIu32 " frames", wake_gate_.sent_frames, wake_gate_.seen_frames);
                wake_gate_reset(&wake_gate_);
                wake_gating_ = false;
            }
#endif
            if (!send_capture_audio(block.samples, block.count)) {
                transport_failed_.store(true);
                break;
            }
        }
    }
}
