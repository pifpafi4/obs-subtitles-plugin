#include "channel-registry.h"

#include <atomic>

uint64_t alloc_channel_id()
{
	static std::atomic<uint64_t> counter{1};
	return counter.fetch_add(1);
}

static std::string join_words(const std::vector<SubWord> &words)
{
	std::string out;
	for (size_t i = 0; i < words.size(); i++) {
		if (i > 0 && !words[i].join)
			out += ' ';
		out += words[i].text;
	}
	return out;
}

ChannelRegistry &ChannelRegistry::instance()
{
	static ChannelRegistry reg;
	return reg;
}

void ChannelRegistry::register_channel(uint64_t id, std::string label, uint32_t argb)
{
	std::lock_guard<std::mutex> lock(mtx_);
	Channel c;
	c.label = std::move(label);
	c.argb = argb;
	channels_[id] = std::move(c);
}

void ChannelRegistry::unregister_channel(uint64_t id)
{
	std::lock_guard<std::mutex> lock(mtx_);
	channels_.erase(id);
}

void ChannelRegistry::set_label(uint64_t id, std::string label)
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto it = channels_.find(id);
	if (it != channels_.end())
		it->second.label = std::move(label);
}

void ChannelRegistry::set_color(uint64_t id, uint32_t argb)
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto it = channels_.find(id);
	if (it != channels_.end()) {
		it->second.argb = argb;
		it->second.generation++;
	}
}

void ChannelRegistry::set_text(uint64_t id, const std::vector<SubWord> &committed,
			       const std::string &open)
{
	std::string text = join_words(committed);
	if (!open.empty()) {
		if (!text.empty())
			text += ' ';
		text += open;
	}

	std::lock_guard<std::mutex> lock(mtx_);
	auto it = channels_.find(id);
	if (it == channels_.end())
		return;
	it->second.text = std::move(text);
	it->second.generation++;
}

bool ChannelRegistry::get(uint64_t id, Snapshot &out)
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto it = channels_.find(id);
	if (it == channels_.end()) {
		out.exists = false;
		return false;
	}
	out.exists = true;
	out.label = it->second.label;
	out.argb = it->second.argb;
	out.text = it->second.text;
	return true;
}

uint64_t ChannelRegistry::generation(uint64_t id)
{
	std::lock_guard<std::mutex> lock(mtx_);
	auto it = channels_.find(id);
	return it == channels_.end() ? 0 : it->second.generation;
}

void ChannelRegistry::list(std::vector<std::pair<uint64_t, std::string>> &out)
{
	out.clear();
	std::lock_guard<std::mutex> lock(mtx_);
	for (auto &kv : channels_)
		out.emplace_back(kv.first, kv.second.label);
}

bool ChannelRegistry::has(uint64_t id)
{
	std::lock_guard<std::mutex> lock(mtx_);
	return channels_.count(id) != 0;
}

uint64_t ChannelRegistry::first() const
{
	std::lock_guard<std::mutex> lock(mtx_);
	if (channels_.empty())
		return 0;
	return channels_.begin()->first;
}
