#pragma once
// One ASR worker per transcription channel (per filter instance).
//
// Owns a background thread that:
//   1. pulls captured audio blocks (48k mono float, interleaved) from a queue,
//   2. resamples them to 16 kHz mono via OBS's audio_resampler,
//   3. feeds the TinyASR streaming session in model-chunk-sized steps,
//   4. parses the returned JSON events (commit/partial/eou) and publishes the
//      rolling transcript to the ChannelRegistry.
//
// The audio-thread entry point (push_audio) only pushes into the queue and
// never blocks or does heavy work.

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "obs-subtitles-plugin.h"

class AsrWorker {
public:
	// sample_rate/channels describe the captured audio (OBS mix settings).
	AsrWorker(uint64_t channel_id, std::string lang, uint32_t sample_rate,
		  uint32_t channels, uint32_t beam);
	~AsrWorker();

	// From the OBS audio thread: mix to mono and enqueue. Never blocks.
	void push_audio(uint32_t frames, const float *const *planes, uint32_t channels);

	void set_lang(const std::string &lang);

	// Clear the displayed text after this many seconds without new words
	// (0 disables clearing).
	void set_clear_after(int seconds);

private:
	void thread_main();
	bool ensure_models(const std::string &lang);
	void release_models();
	bool ensure_session(const std::string &lang);
	void feed_mono16(const float *pcm, size_t n);
	void handle_events(const std::string &json_str);
	void push_available();
	void publish();

	struct Block {
		std::vector<float> mono; // interleaved mono float at src rate
	};

	uint64_t channel_id_;
	std::string lang_;
	uint32_t src_rate_;
	uint32_t beam_;

	std::atomic<int> clear_after_sec_{4};

	std::atomic<bool> stop_{false};
	std::atomic<bool> restart_{false};
	std::thread thread_;

	std::mutex qmutex_;
	std::condition_variable cv_;
	std::deque<Block> queue_;

	// Worker-thread state only.
	void *resampler_ = nullptr;     // audio_resampler_t*
	void *models_ = nullptr;        // tinyasr_models* (shared)
	std::string models_key_;        // data-dir-relative .tzf path of models_
	void *session_ = nullptr;       // tinyasr_session*
	std::vector<float> pending_;    // resampled 16k mono not yet fed
	std::vector<SubWord> committed_;
	std::string open_;
	bool pending_changed_ = false;

	// Silence-clearing bookkeeping (worker thread only).
	std::chrono::steady_clock::time_point last_text_activity_{};
	bool has_text_ = false;
};
