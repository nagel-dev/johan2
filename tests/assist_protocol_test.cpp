#include "assist_protocol.h"
#include <cassert>
#include <iostream>

using Event = AssistProtocol::Event;

static void check_service(const std::string& payload, int id, const char* domain, const char* service,
                          const char* entity, bool has_data) {
    JsonDocument doc;
    assert(!deserializeJson(doc, payload));
    assert(doc["id"] == id && doc["type"] == "call_service");
    assert(doc["domain"] == domain && doc["service"] == service);
    assert(doc.as<JsonObject>().size() == 4 + (entity ? 1u : 0u) + (has_data ? 1u : 0u));
    if (entity) {
        assert(doc["target"].as<JsonObject>().size() == 1 && doc["target"]["entity_id"] == entity);
    } else {
        assert(doc["target"].isNull());
    }
    if (has_data) assert(doc["service_data"].is<JsonObject>());
    else assert(doc["service_data"].isNull());
}

static void service_calls() {
    AssistProtocol p;
    p.receive(R"({"type":"auth_ok"})");
    p.begin("", true);
    check_service(p.state_update("listening"), 2, "input_select", "select_option",
                  "input_select.johan2_assist_state", true);
    check_service(p.local_announcement_status("token", "playing"), 3, "input_text", "set_value",
                  "input_text.johan2_announcement_status", true);
    check_service(p.heartbeat(), 4, "input_button", "press", "input_button.johan2_voice_heartbeat", false);
    check_service(p.wifi_report(-58), 5, "script", "johan2_wifi_report", nullptr, true);
    RuntimeSnapshot snapshot;
    check_service(p.diagnostics_report(snapshot), 6, "script", "johan2_diagnostics_report", nullptr, true);
    check_service(p.pipeline_update("preferred"), 7, "input_text", "set_value",
                  "input_text.johan2_voice_pipeline", true);

    assert(p.receive(R"({"id":2,"type":"result","success":false})") == Event::SyncError);
    assert(p.receive(R"({"id":3,"type":"result","success":false})") == Event::LocalAnnouncementError);
    assert(p.receive(R"({"id":4,"type":"result","success":false})") == Event::SyncError);
    assert(p.receive(R"({"id":5,"type":"result","success":false})") == Event::WifiError);
    assert(p.receive(R"({"id":6,"type":"result","success":false})") == Event::DiagnosticsError);
    assert(p.receive(R"({"id":7,"type":"result","success":false})") == Event::None);
    assert(p.running && p.run_id == 1);
    check_service(p.state_update("processing"), 8, "input_select", "select_option",
                  "input_select.johan2_assist_state", true);
    assert(p.receive(R"({"id":2,"type":"result","success":false})") == Event::None);
    assert(p.receive(R"({"id":8,"type":"result","success":false})") == Event::SyncError);
    p.reset();
    assert(p.receive(R"({"id":8,"type":"result","success":false})") == Event::None);
}

static void intercom_control() {
    AssistProtocol p;
    p.receive(R"({"type":"auth_ok"})");
    JsonDocument request;
    assert(!deserializeJson(request, p.subscribe_intercom()));
    assert(request["type"] == "subscribe_entities");
    assert(request["entity_ids"][0] == "input_boolean.johan2_intercom");
    p.receive(R"({"id":1,"type":"event","event":{"a":{"input_boolean.johan2_intercom":{"s":"on"}}}})");
    assert(!p.intercom_armed);
    p.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_intercom":{"+":{"s":"on"}}}}})");
    assert(p.intercom_armed);
    p.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_intercom":{"+":{"s":"off"}}}}})");
    assert(!p.intercom_armed);
    p.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_intercom":{"+":{"s":"on"}}}}})");
    assert(p.intercom_armed);
    p.receive(R"({"id":1,"type":"event","event":{"r":["input_boolean.johan2_intercom"]}})");
    assert(!p.intercom_armed);
    p.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_intercom":{"+":{"s":"on"}}}}})");
    p.reset();
    assert(!p.intercom_armed);
    p.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_intercom":{"+":{"s":"on"}}}}})");
    assert(!p.intercom_armed);
}

static void wake_word_control() {
    AssistProtocol p;
    assert(!p.passive_wake_allowed());
    p.receive(R"({"type":"auth_ok"})");
    JsonDocument doc;
    deserializeJson(doc, p.subscribe_control());
    assert(doc["entity_ids"][4] == "input_boolean.johan2_wake_word");
    p.receive(R"({"id":999,"type":"event","event":{"a":{"input_boolean.johan2_wake_word":{"s":"on"}}}})");
    assert(!p.passive_wake_allowed());
    p.receive(R"({"id":1,"type":"event","event":{"a":{"input_boolean.johan2_wake_word":{"s":"off"}}}})");
    assert(p.wake_control_ready && !p.wake_word_enabled && !p.passive_wake_allowed());
    deserializeJson(doc, p.begin("", true, nullptr, true));
    assert(doc["start_stage"] == "stt" && !p.waiting_for_wake());
    p.reset();
    assert(!p.wake_control_ready && !p.wake_word_enabled && !p.passive_wake_allowed());
    p.receive(R"({"type":"auth_ok"})");
    deserializeJson(doc, p.subscribe_control());
    const int id = doc["id"];
    const auto change = [&](const char* state) {
        const std::string payload = "{\"id\":" + std::to_string(id) +
            ",\"type\":\"event\",\"event\":{\"c\":{\"input_boolean.johan2_wake_word\":{\"+\":{\"s\":\"" + state + "\"}}}}}";
        p.receive(payload.c_str());
    };
    change("on");
    assert(p.passive_wake_allowed());
    p.begin("");
    assert(p.waiting_for_wake());
    change("off");
    assert(!p.passive_wake_allowed() && p.waiting_for_wake());
    change("on");
    change("unavailable");
    assert(!p.passive_wake_allowed());
    change("on");
    const std::string removal = "{\"id\":" + std::to_string(id) +
        ",\"type\":\"event\",\"event\":{\"r\":[\"input_boolean.johan2_wake_word\"]}}";
    p.receive(removal.c_str());
    assert(!p.passive_wake_allowed());
    // Older HA packages without this helper keep their existing behavior.
    AssistProtocol legacy;
    legacy.receive(R"({"type":"auth_ok"})");
    legacy.subscribe_control();
    legacy.receive(R"({"id":1,"type":"event","event":{"a":{}}})");
    assert(legacy.passive_wake_allowed());
}

static void microphone_demand() {
    AssistProtocol p;
    assert(!p.microphone_needed(true, true)); // Offline never captures.
    p.authenticated = true;
    assert(!p.microphone_needed(true, false)); // Await restored HA controls.
    p.wake_control_ready = true;
    assert(p.microphone_needed(true, false));
    assert(!p.microphone_needed(false, false)); // Another voice owner.
    p.wake_word_enabled = false;
    assert(!p.microphone_needed(true, false));
    assert(p.microphone_needed(true, true)); // Manual start/follow-up pending.
    p.begin("", true, "", true);
    assert(p.microphone_needed(true, false)); // Manual command survives toggle off.
    p.running = false;
    p.stop_running = true;
    assert(p.microphone_needed(true, false)); // Stop listener during an answer.
    p.reset();
    p.authenticated = p.wake_control_ready = true;
    p.begin("", true);
    assert(p.waiting_for_wake());
    p.wake_word_enabled = false;
    assert(!p.microphone_needed(true, false)); // Cancelled passive pipeline.
}

int main() {
    microphone_demand();
    service_calls();
    intercom_control();
    wake_word_control();
    AssistProtocol p;
    AssistProtocol startup;
    JsonDocument startup_request;
    assert(!deserializeJson(startup_request, startup.startup_speech("my-pipeline")));
    assert(startup_request["start_stage"] == "tts" && startup_request["end_stage"] == "tts");
    assert(startup_request["pipeline"] == "my-pipeline");
    assert(startup_request["input"]["text"] == "Johan is gestart.");
    assert(startup.receive(R"({"id":1,"type":"event","event":{"type":"run-start"}})") == Event::None);
    assert(startup.receive(R"({"id":1,"type":"event","event":{"type":"tts-end","data":{"tts_output":{"url":"/api/tts_proxy/example"}}}})") == Event::StartupSpeechReady);
    assert(startup.startup_speech_url("ws://ha.local:8123/api/websocket") == "http://ha.local:8123/api/tts_proxy/example");
    assert(!startup.running && !startup.streaming);
    startup.startup_speech("");
    assert(startup.receive(R"({"id":2,"type":"event","event":{"type":"error"}})") == Event::StartupSpeechFailed);
    // Retire wake audio/VAD before accepting a command. Delayed events from that
    // subscription must not finish the new STT capture or supply a transcript.
    AssistProtocol handoff;
    handoff.begin("", true, "same-conversation");
    handoff.receive(R"({"id":1,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":7}}}})");
    assert(handoff.receive(R"({"id":1,"type":"event","event":{"type":"wake_word-end","data":{"wake_word_output":{"wake_word_id":"hey_jarvis"}}}})") == Event::Wake);
    JsonDocument rotated;
    deserializeJson(rotated, handoff.cancel_run());
    assert(rotated["subscription"] == 1 && !handoff.any_streaming());
    assert(handoff.receive(R"({"id":1,"type":"event","event":{"type":"stt-start"}})") == Event::None);
    deserializeJson(rotated, handoff.begin("", true, "same-conversation", true));
    assert(rotated["id"] == 3 && rotated["start_stage"] == "stt");
    assert(rotated["conversation_id"] == "same-conversation");
    handoff.receive(R"({"id":3,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":9}}}})");
    assert(handoff.receive(R"({"id":3,"type":"event","event":{"type":"stt-start"}})") == Event::Listening);
    for (const char* event : {"stt-vad-start", "stt-vad-end", "stt-end", "error", "run-end"}) {
        const std::string stale = std::string(R"({"id":1,"type":"event","event":{"type":")") + event + R"("}})";
        assert(handoff.receive(stale.c_str()) == Event::None);
        assert(handoff.running && handoff.streaming && handoff.music_muted);
        assert(!handoff.speech_started && handoff.transcript().empty());
        assert(handoff.active_handler() == 9 && !handoff.gate_wake_audio());
    }
    assert(p.receive(R"({"type":"auth_required"})") == Event::Authenticate);
    assert(!p.authenticated && !p.streaming);
    assert(p.receive(R"({"type":"auth_ok"})") == Event::Ready);
    assert(p.authenticated);
    JsonDocument command;
    assert(!deserializeJson(command, p.begin("my-pipeline")));
    assert(command["id"] == 1 && command["pipeline"] == "my-pipeline");
    assert(command["start_stage"] == "wake_word" && command["end_stage"] == "intent");
    assert(command["input"]["sample_rate"] == 16000);
    assert(command["input"]["auto_gain_dbfs"] == 0);
    assert(p.running && !p.streaming);
    assert(!p.gate_wake_audio());
    p.receive(R"({"id":99,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":8}}}})");
    assert(!p.streaming); // Stale/unrelated runs must not change the audio routing.
    p.receive(R"({"id":1,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":7}}}})");
    assert(p.streaming && p.handler == 7);
    assert(p.gate_wake_audio());
    p.stop_streaming = true;
    assert(!p.gate_wake_audio()); // Stop capture must never be speech-gated.
    p.stop_streaming = false;
    assert(p.receive(R"({"id":1,"type":"result","success":true})") == Event::None);
    assert(p.streaming);
    p.receive(R"({"id":1,"type":"event","event":{"type":"wake_word-end","data":{}}})");
    assert(!p.command_active); // Silence timeout is not a wake word.
    assert(p.receive(R"({"id":1,"type":"event","event":{"type":"wake_word-end","data":{"wake_word_output":{"wake_word_id":"hey_jarvis"}}}})") == Event::Wake);
    assert(p.command_active && p.music_muted);
    assert(!p.gate_wake_audio());
    p.receive(R"({"id":1,"type":"event","event":{"type":"stt-vad-end"}})");
    assert(p.command_active && !p.music_muted); // Music resumes while the command is processed.
    assert(p.receive(R"({"id":1,"type":"event","event":{"type":"stt-end","data":{"stt_output":{"text":"turn on the light"}}}})") == Event::Transcript);
    assert(p.transcript() == "turn on the light");
    p.receive(R"({"id":1,"type":"event","event":{"type":"stt-end"}})");
    assert(!p.streaming && p.command_active && !p.music_muted); // Still cancellable; music keeps playing.
    assert(p.receive(R"({"id":1,"type":"event","event":{"type":"run-end"}})") == Event::Finished);
    assert(!p.running && !p.command_active);
    deserializeJson(command, p.begin(""));
    assert(command["id"] == 2 && command["pipeline"].isNull());
    p.receive(R"({"id":1,"type":"event","event":{"type":"error"}})");
    assert(p.running); // Late previous-run errors cannot cancel a new run.
    assert(p.receive(R"({"id":2,"type":"result","success":false})") == Event::Error);
    assert(!p.running);
    p.begin("");
    assert(p.receive(R"({"id":3,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":256}}}})") == Event::Error);
    assert(!p.running && !p.streaming);
    p.begin("");
    assert(p.receive("not json") == Event::Error && !p.running);
    p.begin("");
    assert(p.receive(R"({"type":"auth_invalid"})") == Event::AuthInvalid);
    assert(!p.authenticated && !p.running && !p.streaming && !p.command_active);
    p.receive(R"({"type":"auth_ok"})");
    p.begin("");
    assert(p.receive(R"({"id":6,"type":"event","event":{"type":"error","data":{"code":"wake-word-timeout"}}})") == Event::Finished);
    assert(!p.running && !p.streaming);
    // The TTS answer must become one announcement, using a distinct, monotonic ID.
    AssistProtocol reply;
    reply.receive(R"({"type":"auth_ok"})");
    deserializeJson(command, reply.begin("", true));
    assert(command["end_stage"] == "tts");
    assert(reply.receive(R"({"id":99,"type":"event","event":{"type":"tts-end","data":{"tts_output":{"url":"/wrong.wav"}}}})") == Event::None);
    assert(reply.receive(R"({"id":1,"type":"event","event":{"type":"tts-end","data":{"tts_output":{"media_id":"media-source://tts/answer","url":"/api/tts_proxy/answer.wav","mime_type":"audio/wav"}}}})") == Event::SpeechReady);
    assert(!reply.command_active && !reply.streaming);
    assert(reply.announcement("light.wrong", "ws://haos.home:8123/api/websocket").empty());
    deserializeJson(command, reply.announcement("media_player.test", "ws://haos.home:8123/api/websocket"));
    assert(command["id"] == 2 && command["type"] == "call_service");
    assert(command["target"]["entity_id"] == "media_player.test");
    assert(command["service_data"]["media_content_id"] == "media-source://tts/answer");
    assert(command["service_data"]["announce"] == true);
    assert(command["service_data"]["extra"]["use_pre_announce"] == false);
    assert(reply.announcement_pending);
    assert(reply.announcement("media_player.test", "ws://haos.home:8123/api/websocket").empty());
    assert(reply.receive(R"({"id":1,"type":"event","event":{"type":"tts-end"}})") == Event::None);
    reply.receive(R"({"id":1,"type":"event","event":{"type":"run-end"}})");
    assert(!reply.running && reply.announcement_pending);
    assert(reply.receive(R"({"id":2,"type":"result","success":true})") == Event::PlaybackAccepted);
    assert(!reply.announcement_pending);
    deserializeJson(command, reply.begin("", true));
    assert(command["id"] == 3);
    reply.receive(R"({"id":3,"type":"event","event":{"type":"tts-end","data":{"tts_output":{"url":"/api/tts_proxy/a.wav"}}}})");
    deserializeJson(command, reply.announcement("media_player.test", "wss://haos.home:8123/api/websocket"));
    assert(command["id"] == 4);
    assert(command["service_data"]["media_content_id"] == "https://haos.home:8123/api/tts_proxy/a.wav");
    assert(reply.receive(R"({"id":4,"type":"result","success":false})") == Event::PlaybackFailed);
    assert(!reply.announcement_pending);
    reply.reset();
    assert(!reply.command_active && !reply.announcement_pending && !reply.streaming);
    reply.begin("", true);
    reply.receive(R"({"id":5,"type":"event","event":{"type":"tts-end","data":{"tts_output":{"url":"file:///tmp/a.wav"}}}})");
    assert(reply.announcement("media_player.test", "ws://haos.home:8123/api/websocket").empty());
    assert(!reply.announcement_pending);
    AssistProtocol sync;
    assert(sync.receive(R"({"type":"auth_ok"})") == Event::Ready);
    deserializeJson(command, sync.subscribe_control());
    assert(command["id"] == 1 && command["type"] == "subscribe_entities");
    assert(command["entity_ids"][0] == "input_button.johan2_assist_start");
    assert(command["entity_ids"][1] == "input_button.johan2_assist_cancel");
    deserializeJson(command, sync.begin("", true, "shared-conversation", true));
    assert(command["id"] == 2 && command["start_stage"] == "stt");
    assert(command["conversation_id"] == "shared-conversation");
    assert(sync.receive(R"({"id":99,"type":"event","event":{"c":{"input_button.johan2_assist_start":{"+":{"s":"new"}}}}})") == Event::None);
    assert(sync.receive(R"({"id":1,"type":"event","event":{"a":{"input_button.johan2_assist_start":{"s":"old"}}}})") == Event::None);
    assert(sync.receive(R"({"id":1,"type":"event","event":{"c":{"input_button.johan2_assist_start":{"+":{"s":"old"}}}}})") == Event::None);
    assert(sync.receive(R"({"id":1,"type":"event","event":{"c":{"input_button.johan2_assist_start":{"+":{"s":"new"}}}}})") == Event::RemoteStart);
    assert(sync.receive(R"({"id":1,"type":"event","event":{"c":{"input_button.johan2_assist_start":{"+":{"s":"new"}}}}})") == Event::None);
    assert(sync.receive(R"({"id":1,"type":"event","event":{"c":{"input_button.johan2_assist_cancel":{"+":{"s":"new"}}}}})") == Event::RemoteCancel);
    assert(sync.receive(R"({"id":1,"type":"event","event":{"c":{"input_button.johan2_assist_start":{"+":{"s":"unavailable"}}}}})") == Event::None);
    assert(sync.receive(R"({"id":1,"type":"result","success":false,"error":{"code":"unauthorized"}})") == Event::SyncError);
    deserializeJson(command, sync.state_update("listening"));
    assert(command["id"] == 3 && command["target"]["entity_id"] == "input_select.johan2_assist_state");
    assert(command["service_data"]["option"] == "listening");
    assert(sync.run_id == 2); // UI/service traffic must not replace the active run.
    assert(sync.receive(R"({"id":3,"type":"result","success":true})") == Event::None);
    sync.receive(R"({"id":2,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":7}}}})");
    assert(sync.streaming);
    assert(sync.receive(R"({"id":2,"type":"event","event":{"type":"stt-start"}})") == Event::Listening);
    assert(sync.command_active);
    assert(sync.receive(R"({"id":2,"type":"event","event":{"type":"stt-vad-end"}})") == Event::Processing);
    assert(sync.receive(R"({"id":2,"type":"event","event":{"type":"stt-end","data":{"stt_output":{"text":""}}}})") == Event::Processing);
    assert(!sync.streaming);
    sync.reset();
    assert(sync.receive(R"({"id":1,"type":"event","event":{"c":{"input_button.johan2_assist_start":{"+":{"s":"later"}}}}})") == Event::None);
    deserializeJson(command, sync.begin(""));
    assert(command["id"] == 4 && command["start_stage"] == "wake_word");
    assert(sync.receive(R"({"id":2,"type":"event","event":{"type":"stt-start"}})") == Event::None);
    AssistProtocol cancel;
    cancel.begin("", false, nullptr, false);
    cancel.receive(R"({"id":1,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":1}}}})");
    deserializeJson(command, cancel.cancel_run());
    assert(command["type"] == "unsubscribe_events" && command["subscription"] == 1);
    assert(!cancel.running && !cancel.streaming && !cancel.command_active);
    deserializeJson(command, cancel.begin("", false, nullptr, true));
    assert(command["id"] == 3 && command["start_stage"] == "stt");
    assert(cancel.receive(R"({"id":1,"type":"event","event":{"type":"run-end"}})") == Event::None);
    assert(cancel.running);
    assert(cancel.receive(R"({"id":3,"type":"event","event":{"type":"error","data":{"code":"stt-no-text-recognized"}}})") == Event::Finished);
    assert(cancel.error_code() == "stt-no-text-recognized");
    assert(!cancel.running && !cancel.unclear && !cancel.wants_followup(false, false));
    deserializeJson(command, cancel.begin_stop("pl"));
    assert(command["id"] == 4 && command["start_stage"] == "stt" && command["end_stage"] == "stt" && cancel.stop_running);
    cancel.receive(R"({"id":4,"type":"event","event":{"type":"run-start","data":{"runner_data":{"stt_binary_handler_id":9}}}})");
    assert(cancel.stop_streaming && cancel.active_handler() == 9);
    assert(cancel.receive(R"({"id":4,"type":"event","event":{"type":"stt-end","data":{"stt_output":{"text":"stop"}}}})") == Event::StopTranscript);
    assert(cancel.stop_transcript() == "stop" && !cancel.stop_streaming);
    cancel.receive(R"({"id":4,"type":"event","event":{"type":"run-end"}})");
    assert(!cancel.stop_running);
    deserializeJson(command, cancel.cancel_stop());
    assert(command["type"] == "unsubscribe_events");
    AssistProtocol unclear;
    unclear.begin("", true, nullptr, true);
    assert(!unclear.unclear && !unclear.speech_started);
    unclear.receive(R"({"id":1,"type":"event","event":{"type":"stt-vad-start"}})");
    assert(unclear.speech_started);
    unclear.receive(R"({"id":1,"type":"event","event":{"type":"intent-end","data":{"intent_output":{"response":{"response_type":"error","data":{"code":"no_intent_match"}}}}}})");
    assert(unclear.unclear);
    unclear.begin("", true, nullptr, true);
    unclear.receive(R"({"id":2,"type":"event","event":{"type":"stt-vad-start"}})");
    assert(unclear.receive(R"({"id":2,"type":"event","event":{"type":"error","data":{"code":"stt-no-text-recognized"}}})") == Event::Finished);
    assert(!unclear.unclear && !unclear.wants_followup(false, false));
    unclear.begin("", true, nullptr, true);
    unclear.receive(R"({"id":3,"type":"event","event":{"type":"intent-end","data":{"intent_output":{"continue_conversation":true,"response":{"response_type":"action_done"}}}}})");
    assert(unclear.continue_conversation && !unclear.unclear);
    unclear.begin("", true, nullptr, true);
    unclear.receive(R"({"id":4,"type":"event","event":{"type":"intent-end","data":{"intent_output":{"response":{"response_type":"action_done","speech":{"plain":{"speech":"Welke kamer? "}}}}}}})");
    assert(unclear.continue_conversation);
    unclear.begin("", true, nullptr, true);
    unclear.receive(R"({"id":5,"type":"event","event":{"type":"intent-end","data":{"intent_output":{"response":{"response_type":"action_done","speech":{"plain":{"speech":"Klaar."}}}}}}})");
    assert(!unclear.continue_conversation);
    assert(!unclear.wants_followup(true, true));
    AssistProtocol no_text_result;
    no_text_result.begin("", true, nullptr, true);
    assert(no_text_result.receive(R"({"id":1,"type":"result","success":false,"error":{"code":"stt-no-text-recognized"}})") == Event::Finished);
    assert(!no_text_result.running && !no_text_result.wants_followup(false, false));
    unclear.continue_conversation = true;
    assert(unclear.wants_followup(false, false));
    assert(!unclear.wants_followup(true, true)); // VAD alone cannot repeat a question.
    unclear.receive(R"({"id":5,"type":"event","event":{"type":"stt-end","data":{"stt_output":{"text":"Keuken"}}}})");
    assert(unclear.wants_followup(true, true));
    unclear.begin("", true, nullptr, true);
    assert(unclear.transcript().empty());
    unclear.unclear = true;
    assert(unclear.wants_followup(false, false));
    assert(!unclear.wants_followup(true, true));
    unclear.reset();
    assert(!unclear.unclear && !unclear.continue_conversation && !unclear.speech_started);
    AssistProtocol quiet;
    quiet.begin("", true, nullptr, true);
    assert(quiet.receive(R"({"id":1,"type":"event","event":{"type":"intent-end","data":{"intent_output":{"response":{"response_type":"error","data":{"code":"unknown"},"speech":{"plain":{"speech":"Unable to get response"}}}}}}})") == Event::Silent);
    assert(quiet.silent && !quiet.unclear && !quiet.continue_conversation && quiet.reply_text().empty());
    assert(quiet.receive(R"({"id":1,"type":"event","event":{"type":"tts-end","data":{"tts_output":{"media_id":"media-source://tts/err","url":"/api/tts_proxy/err.wav"}}}})") == Event::None);
    assert(quiet.reply_url("ws://ha/api/websocket").empty() && quiet.receive(R"({"id":1,"type":"event","event":{"type":"run-end"}})") == Event::Finished);
    quiet.begin("", true, nullptr, true);
    assert(!quiet.silent);
    AssistProtocol fixed_gain;
    deserializeJson(command, fixed_gain.begin("", true, nullptr, true));
    assert(command["start_stage"] == "stt" && command["input"]["auto_gain_dbfs"] == 0);
    deserializeJson(command, fixed_gain.begin_stop(""));
    assert(command["input"]["auto_gain_dbfs"] == 0);
    AssistProtocol owner;
    owner.receive(R"({"type":"auth_ok"})");
    deserializeJson(command, owner.subscribe_control());
    assert(command["entity_ids"][2] == "input_select.voice_device");
    assert(!owner.owns_voice); // Missing helpers must never enable a second microphone.
    assert(owner.receive(R"({"id":1,"type":"event","event":{"a":{"input_select.voice_device":{"s":"johan2"}}}})") == Event::OwnerChanged);
    assert(owner.owns_voice);
    assert(owner.receive(R"({"id":99,"type":"event","event":{"c":{"input_select.voice_device":{"+":{"s":"homedash"}}}}})") == Event::None);
    assert(owner.owns_voice); // A stale subscription cannot revoke the live lease.
    owner.receive(R"({"id":1,"type":"event","event":{"r":["input_button.johan2_assist_start"]}})");
    assert(owner.owns_voice);
    assert(owner.receive(R"({"id":1,"type":"event","event":{"c":{"input_select.voice_device":{"+":{"s":"homedash"}}}}})") == Event::OwnerChanged);
    assert(!owner.owns_voice);
    owner.receive(R"({"id":1,"type":"event","event":{"a":{"input_select.voice_device":{"s":"johan2"}}}})");
    assert(owner.receive(R"({"id":1,"type":"event","event":{"r":["input_select.voice_device"]}})") == Event::OwnerChanged);
    assert(!owner.owns_voice);
    assert(command["entity_ids"][3] == "input_boolean.johan2_listening_cue");
    assert(owner.end_cue_enabled); // Only the end cue follows the HA choice.
    assert(owner.receive(R"({"id":1,"type":"event","event":{"a":{"input_boolean.johan2_listening_cue":{"s":"off"}}}})") == Event::None);
    assert(!owner.end_cue_enabled);
    owner.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_listening_cue":{"+":{"s":"unavailable"}}}}})");
    assert(!owner.end_cue_enabled); // Transient unavailability keeps the last choice.
    owner.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_listening_cue":{"+":{"s":"on"}}}}})");
    assert(owner.end_cue_enabled);
    owner.receive(R"({"id":1,"type":"event","event":{"c":{"input_boolean.johan2_listening_cue":{"+":{"s":"off"}}}}})");
    owner.receive(R"({"id":1,"type":"event","event":{"r":["input_boolean.johan2_listening_cue"]}})");
    assert(owner.end_cue_enabled); // A removed helper restores the end-cue default.
    deserializeJson(command, owner.heartbeat());
    assert(command["domain"] == "input_button" && command["service"] == "press");
    assert(command["target"]["entity_id"] == "input_button.johan2_voice_heartbeat");
    deserializeJson(command, owner.pipeline_update("same-assistant"));
    assert(command["service_data"]["value"] == "same-assistant");
    owner.reset();
    assert(!owner.owns_voice && !owner.authenticated);
    AssistProtocol wifi;
    wifi.receive(R"({"type":"auth_ok"})");
    wifi.begin("", true);
    deserializeJson(command, wifi.wifi_report(-58));
    assert(command["id"] == 2 && command["type"] == "call_service");
    assert(command["domain"] == "script" && command["service"] == "johan2_wifi_report");
    assert(command["service_data"]["rssi"].is<int>() && command["service_data"]["rssi"] == -58);
    assert(wifi.run_id == 1 && wifi.running && !wifi.owns_voice);
    assert(wifi.receive(R"({"id":2,"type":"result","success":true})") == Event::None);
    deserializeJson(command, wifi.wifi_report(-75));
    assert(command["id"] == 3 && command["service_data"]["rssi"] == -75);
    assert(wifi.receive(R"({"id":3,"type":"result","success":false,"error":{"code":"not_found"}})") == Event::WifiError);
    assert(wifi.running && wifi.authenticated); // Telemetry failure must not interrupt Assist.
    assert(wifi.receive(R"({"id":99,"type":"result","success":false})") == Event::None);
    wifi.reset();
    assert(wifi.receive(R"({"id":3,"type":"result","success":false})") == Event::None);
    std::cout << "Assist protocol tests passed\n";
}
