#pragma once
// A shared, thread-safe registry of transcription "channels".
//
// Each ASR filter instance owns one channel (identified by a uint64 id).
// The filter's worker thread writes recognized text into its channel; the
// caption sources read a snapshot of their selected channel from here.
// A "generation" counter increments on every text change so renderers can
// rebuild their texture only when the text actually changed.

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "obs-subtitles-plugin.h"

class ChannelRegistry {
public:
	static ChannelRegistry &instance();

	// Copies of channel state taken under the lock, safe for the render thread.
	struct Snapshot {
		std::string label;
		uint32_t argb = 0xFFFFFFFF;
		std::string text;
		bool exists = false;
	};

	void register_channel(uint64_t id, std::string label, uint32_t argb);
	void unregister_channel(uint64_t id);
	void set_label(uint64_t id, std::string label);
	void set_color(uint64_t id, uint32_t argb);
	// committed words + current partial text => builds the display string.
	void set_text(uint64_t id, const std::vector<SubWord> &committed,
		      const std::string &open);

	bool get(uint64_t id, Snapshot &out);
	uint64_t generation(uint64_t id); // 0 if the channel does not exist

	// Active channels, ordered by id — used for the caption source's picker.
	void list(std::vector<std::pair<uint64_t, std::string>> &out);
	bool has(uint64_t id);
	uint64_t first() const;

private:
	ChannelRegistry() = default;

	struct Channel {
		std::string label;
		uint32_t argb = 0xFFFFFFFF;
		std::string text;
		uint64_t generation = 0;
	};

	mutable std::mutex mtx_;
	std::unordered_map<uint64_t, Channel> channels_;
};

// Allocates a new unique channel id (process-wide, never reused).
uint64_t alloc_channel_id();
