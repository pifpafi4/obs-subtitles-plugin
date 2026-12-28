#include "asr-worker.h"

#include <obs-module.h>
#include <media-io/audio-resampler.h>

#include <map>

#include "tinyasr.h"
#include "json.hpp"
#include "channel-registry.h"
#include "model-catalog.h"

// Max number of committed words kept for display (FIFO).
static constexpr size_t kMaxCommittedWords = 600;
// Max pending audio blocks (10 ms each); beyond this we drop the oldest so
// the audio thread never blocks and memory stays bounded.
static constexpr size_t kMaxQueuedBlocks = 600;
// Shared VAD and paragraph models (the recognizer .tzf is chosen per language).
static constexpr const char *kModelVadFile = "models/silero_vad.onnx";
static constexpr const char *kModelParaFile = "models/tinypar.tpar";

namespace {

// Resolve a file inside the plugin's data directory (freed with bfree).
std::string module_file(const char *file)
{
	char *p = obs_find_module_file(obs_current_module(), file);
	std::string s = p ? p : "";
	if (p)
		bfree(p);
	return s;
}

// Shared TinyASR model instances, keyed by data-dir-relative .tzf path
// (one loaded model per language family, shared by all channels using it).
struct SharedModelEntry {
	tinyasr_models *m = nullptr;
	int refs = 0;
};

struct SharedModels {
	std::mutex mtx;
	std::map<std::string, SharedModelEntry> entries;
};

SharedModels &shared_models()
{
	static SharedModels sm;
	return sm;
}

} // namespace

AsrWorker::AsrWorker(uint64_t channel_id, std::string lang, uint32_t sample_rate,
		     uint32_t channels, uint32_t beam)
	: channel_id_(channel_id),
	  lang_(std::move(lang)),
	  src_rate_(sample_rate),
	  beam_(beam)
{
	(void)channels; // we downmix to mono before queuing
	thread_ = std::thread(&AsrWorker::thread_main, this);
}

AsrWorker::~AsrWorker()
{
	stop_ = true;
	cv_.notify_all();
	if (thread_.joinable())
		thread_.join();
}

void AsrWorker::push_audio(uint32_t frames, const float *const *planes, uint32_t channels)
{
	if (!frames || !planes || !planes[0])
		return;
	if (stop_)
		return;

	// Downmix to mono (simple average) on the audio thread — cheap.
	Block b;
	b.mono.resize(frames);
	if (channels >= 2 && planes[1]) {
		const float *l = planes[0];
		const float *r = planes[1];
		for (uint32_t i = 0; i < frames; i++)
			b.mono[i] = (l[i] + r[i]) * 0.5f;
	} else {
		const float *s = planes[0];
		for (uint32_t i = 0; i < frames; i++)
			b.mono[i] = s[i];
	}

	{
		std::lock_guard<std::mutex> lock(qmutex_);
		if (queue_.size() >= kMaxQueuedBlocks)
			queue_.pop_front();
		queue_.push_back(std::move(b));
	}
	cv_.notify_one();
}

void AsrWorker::set_lang(const std::string &lang)
{
	std::lock_guard<std::mutex> lock(qmutex_);
	if (lang_ != lang) {
		lang_ = lang;
		// restart the session from the worker thread via flag
		restart_ = true;
		cv_.notify_one();
	}
}

void AsrWorker::set_clear_after(int seconds)
{
	if (seconds < 0)
		seconds = 0;
	clear_after_sec_.store(seconds);
	cv_.notify_one();
}

bool AsrWorker::ensure_models(const std::string &lang)
{
	const std::string rel = catalog_model_for_lang(lang);
	if (rel.empty()) {
		blog(LOG_WARNING,
		     "[obs-subtitles] no model for language '%s' (check models/other/languages.json)",
		     lang.c_str());
		return false;
	}
	if (models_ && models_key_ == rel)
		return true;
	if (models_)
		release_models();

	SharedModels &sm = shared_models();
	std::lock_guard<std::mutex> lock(sm.mtx);
	auto it = sm.entries.find(rel);
	if (it == sm.entries.end() || !it->second.m) {
		char err[512] = {0};
		const std::string asr = module_file(rel.c_str());
		const std::string vad = module_file(kModelVadFile);
		tinyasr_models *m = nullptr;
		if (!asr.empty() && !vad.empty()) {
			m = tinyasr_load_file(asr.c_str(), vad.c_str(), err, sizeof(err));
			if (m) {
				const std::string para = module_file(kModelParaFile);
				if (!para.empty())
					tinyasr_set_para_file(m, para.c_str(), err, sizeof(err));
				tinyasr_set_threads(m, 4);
			} else {
				blog(LOG_WARNING, "[obs-subtitles] tinyasr_load_file(%s) failed: %s",
				     rel.c_str(), err);
			}
		} else {
			blog(LOG_WARNING, "[obs-subtitles] model file not found: %s", rel.c_str());
		}
		if (!m)
			return false;
		auto &entry = sm.entries[rel];
		entry.m = m;
		entry.refs = 0;
	}
	auto &entry = sm.entries[rel];
	entry.refs++;
	models_ = entry.m;
	models_key_ = rel;
	blog(LOG_INFO, "[obs-subtitles] model loaded: %s (lang=%s)", rel.c_str(), lang.c_str());
	return true;
}

void AsrWorker::release_models()
{
	if (!models_)
		return;
	SharedModels &sm = shared_models();
	{
		std::lock_guard<std::mutex> lock(sm.mtx);
		auto it = sm.entries.find(models_key_);
		if (it != sm.entries.end() && --it->second.refs <= 0) {
			tinyasr_free(it->second.m);
			sm.entries.erase(it);
			blog(LOG_INFO, "[obs-subtitles] model unloaded: %s", models_key_.c_str());
		}
	}
	models_ = nullptr;
	models_key_.clear();
}

bool AsrWorker::ensure_session(const std::string &lang)
{
	if (session_)
		return true;
	if (!ensure_models(lang))
		return false;

	char err[512] = {0};
	// clock=NULL, beam from settings, low_cpu=1 (friendly for live use).
	tinyasr_session *s = tinyasr_session_new((const tinyasr_models *)models_, lang.c_str(),
						 nullptr, beam_, 1, err, sizeof(err));
	if (!s) {
		blog(LOG_WARNING, "[obs-subtitles] tinyasr_session_new(%s) failed: %s",
		     lang.c_str(), err);
		return false;
	}
	session_ = s;
	pending_.clear();
	committed_.clear();
	open_.clear();
	return true;
}

void AsrWorker::publish()
{
	ChannelRegistry::instance().set_text(channel_id_, committed_, open_);
}

void AsrWorker::handle_events(const std::string &json_str)
{
	if (json_str.empty() || json_str == "[]")
		return;

	nlohmann::json j;
	try {
		j = nlohmann::json::parse(json_str.c_str());
	} catch (...) {
		blog(LOG_WARNING, "[obs-subtitles] bad JSON from tinyasr: %s", json_str.c_str());
		return;
	}
	if (!j.is_array())
		return;

	pending_changed_ = false;

	for (const auto &ev : j) {
		if (!ev.is_object())
			continue;
		std::string type = ev.value("type", "");
		if (type == "commit" || type == "replace") {
			if (type == "replace")
				committed_.clear();
			if (ev.contains("words") && ev["words"].is_array()) {
				for (const auto &w : ev["words"]) {
					if (!w.is_object())
						continue;
					SubWord sw;
					sw.text = w.value("text", "");
					sw.join = w.value("join", false);
					committed_.push_back(std::move(sw));
				}
				// keep the rolling window bounded
				if (committed_.size() > kMaxCommittedWords) {
					size_t drop = committed_.size() - kMaxCommittedWords;
					committed_.erase(committed_.begin(),
							 committed_.begin() + (long)drop);
				}
			}
			pending_changed_ = true;
		} else if (type == "partial") {
			open_.clear();
			for (const char *key : {"open", "tail"}) {
				if (!ev.contains(key) || !ev[key].is_array())
					continue;
				for (const auto &w : ev[key]) {
					if (!w.is_object())
						continue;
					const std::string t = w.value("text", "");
					bool join = w.value("join", false);
					if (t.empty())
						continue;
					if (!open_.empty() && !join)
						open_ += ' ';
					open_ += t;
				}
			}
			pending_changed_ = true;
		} // "eou": nothing to do — committed already carries the words
	}

	if (pending_changed_) {
		last_text_activity_ = std::chrono::steady_clock::now();
		has_text_ = !(committed_.empty() && open_.empty());
		publish();
	}
}

void AsrWorker::feed_mono16(const float *pcm, size_t n)
{
	if (!session_ || !n || !pcm)
		return;

	size_t chunk_ms = tinyasr_chunk_ms((const tinyasr_models *)models_);
	size_t chunk_n = (size_t)chunk_ms * 16u; // samples per chunk at 16 kHz
	if (!chunk_n) {
		pending_.clear();
		return;
	}

	pending_.insert(pending_.end(), pcm, pcm + n);

	while (pending_.size() >= chunk_n) {
		const char *json = tinyasr_session_push((tinyasr_session *)session_,
							pending_.data(), chunk_n);
		if (json) {
			std::string s(json);
			handle_events(s);
		}
		pending_.erase(pending_.begin(), pending_.begin() + (long)chunk_n);
	}
}

void AsrWorker::push_available()
{
	while (true) {
		Block b;
		{
			std::lock_guard<std::mutex> lock(qmutex_);
			if (queue_.empty())
				break;
			b = std::move(queue_.front());
			queue_.pop_front();
		}

		// Resample the mono block 48k -> 16k via OBS's resampler.
		audio_resampler_t *res = (audio_resampler_t *)resampler_;
		if (res && !b.mono.empty()) {
			uint8_t *out[1] = {nullptr};
			uint32_t out_frames = 0;
			uint64_t ts = 0;
			uint8_t *in[1] = {(uint8_t *)b.mono.data()};
			if (audio_resampler_resample(res, out, &out_frames, &ts, (const uint8_t *const *)in,
						     (uint32_t)b.mono.size())) {
				// out[0] points to the resampler's internal buffer — do NOT free it;
				// it is overwritten on the next call, so consume it now.
				if (out[0] && out_frames > 0)
					feed_mono16((const float *)out[0], out_frames);
			}
		}
	}
}

void AsrWorker::thread_main()
{
	// Create the resampler (later src rate might change in OBS settings, but
	// we assume it is stable for the lifetime of the filter).
	struct resample_info dst = {};
	dst.samples_per_sec = 16000;
	dst.format = AUDIO_FORMAT_FLOAT;
	dst.speakers = SPEAKERS_MONO;

	struct resample_info src = {};
	src.samples_per_sec = src_rate_ ? src_rate_ : 48000;
	src.format = AUDIO_FORMAT_FLOAT;
	src.speakers = SPEAKERS_MONO;

	resampler_ = audio_resampler_create(&dst, &src);
	if (!resampler_)
		blog(LOG_WARNING, "[obs-subtitles] audio_resampler_create failed");

	{
		std::string lang0;
		{
			std::lock_guard<std::mutex> lk(qmutex_);
			lang0 = lang_;
		}
		ensure_session(lang0);
	}
	publish();
	last_text_activity_ = std::chrono::steady_clock::now();
	has_text_ = false;

	std::unique_lock<std::mutex> lock(qmutex_);
	while (true) {
		cv_.wait_for(lock, std::chrono::milliseconds(200),
			     [&] { return stop_ || !queue_.empty() || restart_; });
		if (restart_) {
			// Different language: recreate the session.
			restart_ = false;
			std::string lang_now = lang_;
			lock.unlock();
			if (session_) {
				tinyasr_session_free((tinyasr_session *)session_);
				session_ = nullptr;
			}
			committed_.clear();
			open_.clear();
			pending_.clear();
			has_text_ = false;
			last_text_activity_ = std::chrono::steady_clock::now();
			// ensure_session -> ensure_models switches the model if the new
			// language lives in a different .tzf (and keeps it otherwise).
			ensure_session(lang_now);
			publish();
			lock.lock();
			continue;
		}

		// Silence timeout: hide the widget by clearing the text after N
		// seconds without new recognized words.
		int clear_sec = clear_after_sec_.load();
		if (clear_sec > 0 && has_text_ && session_) {
			auto now = std::chrono::steady_clock::now();
			if (now - last_text_activity_ >= std::chrono::seconds(clear_sec)) {
				committed_.clear();
				open_.clear();
				has_text_ = false;
				publish();
			}
		}

		if (stop_ && queue_.empty())
			break;
		lock.unlock();

		push_available();

		// Best-effort: if a full chunk is pending but nothing else came in,
		// feed it so partials keep flowing during pauses.
		lock.lock();
	}
	lock.unlock();

	// Drain remaining audio, then finish the session so the tail is committed.
	push_available();
	while (!pending_.empty() && session_) {
		size_t chunk_ms = tinyasr_chunk_ms((const tinyasr_models *)models_);
		size_t chunk_n = (size_t)chunk_ms * 16u;
		if (!chunk_n)
			break;
		size_t n = pending_.size() < chunk_n ? pending_.size() : chunk_n;
		const char *json = tinyasr_session_push((tinyasr_session *)session_, pending_.data(), n);
		if (json) {
			std::string s(json);
			handle_events(s);
		}
		pending_.erase(pending_.begin(), pending_.begin() + (long)n);
	}

	if (session_) {
		const char *json = tinyasr_session_finish((tinyasr_session *)session_);
		if (json) {
			std::string s(json);
			handle_events(s);
		}
		tinyasr_session_free((tinyasr_session *)session_);
		session_ = nullptr;
	}

	if (resampler_) {
		audio_resampler_destroy((audio_resampler_t *)resampler_);
		resampler_ = nullptr;
	}

	// Release the shared model reference (frees the model if it was the last).
	if (models_)
		release_models();
}
