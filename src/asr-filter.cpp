#include "asr-filter.h"

#include <obs-module.h>

#include <atomic>
#include <string>

#include "asr-worker.h"
#include "channel-registry.h"
#include "model-catalog.h"
#include "obs-subtitles-plugin.h"

namespace {

struct AsrFilterData {
	uint64_t channel_id = 0;
	AsrWorker *worker = nullptr;
	std::string label;
	uint32_t argb = 0xFFFFFFFF;
	uint32_t channels = 2;
	obs_source_t *source = nullptr;
	std::atomic<bool> pending_auto_label{false};
};

const char *filter_get_name(void *)
{
	return obs_module_text("AsrFilter.Name");
}

void filter_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "lang", "ru");
	// OBS color ints are ABGR (0xAABBGGRR): mint #6EE7B7 with full alpha.
	obs_data_set_default_int(settings, "color", 0xFFB7E76E);
	obs_data_set_default_string(settings, "label", "");
	obs_data_set_default_int(settings, "quality", 1); // 0=fast,1=accurate
	obs_data_set_default_int(settings, "clear_after", 4); // seconds of silence -> clear
}

uint32_t filter_quality_to_beam(int quality)
{
	return quality == 0 ? 1 : 0; // 0 => model default (beam 4)
}

std::string filter_label_from_settings(obs_data_t *settings, obs_source_t *source)
{
	const char *l = obs_data_get_string(settings, "label");
	if (l && *l)
		return std::string(l);
	obs_source_t *parent = obs_filter_get_parent(source);
	const char *pn = parent ? obs_source_get_name(parent) : nullptr;
	return pn ? std::string(pn) : std::string("channel");
}

void *filter_create(obs_data_t *settings, obs_source_t *source)
{
	auto *d = new AsrFilterData();
	d->channel_id = alloc_channel_id();
	d->source = source;
	d->argb = (uint32_t)obs_data_get_int(settings, "color");
	d->label = filter_label_from_settings(settings, source);
	{
		const char *l = obs_data_get_string(settings, "label");
		// When no explicit label is set, resolve the parent source's name
		// lazily (the parent is not attached yet when loading a scene).
		d->pending_auto_label = !(l && *l);
	}

	uint32_t sr = 48000;
	uint32_t channels = 2;
	struct obs_audio_info ai;
	if (obs_get_audio_info(&ai)) {
		if (ai.samples_per_sec)
			sr = ai.samples_per_sec;
		channels = (uint32_t)get_audio_channels(ai.speakers);
		if (!channels)
			channels = 2;
	}
	d->channels = channels;

	std::string lang = obs_data_get_string(settings, "lang");
	if (lang.empty())
		lang = "ru";
	uint32_t beam = filter_quality_to_beam((int)obs_data_get_int(settings, "quality"));

	ChannelRegistry::instance().register_channel(d->channel_id, d->label, d->argb);
	d->worker = new AsrWorker(d->channel_id, lang, sr, channels, beam);
	d->worker->set_clear_after((int)obs_data_get_int(settings, "clear_after"));

	blog(LOG_INFO, "[obs-subtitles] channel %llu created (label='%s', lang=%s, sr=%u, ch=%u)",
	     (unsigned long long)d->channel_id, d->label.c_str(), lang.c_str(), sr, channels);
	return d;
}

void filter_destroy(void *data)
{
	auto *d = (AsrFilterData *)data;
	ChannelRegistry::instance().unregister_channel(d->channel_id);
	if (d->worker) {
		delete d->worker;
		d->worker = nullptr;
	}
	delete d;
}

void filter_update(void *data, obs_data_t *settings)
{
	auto *d = (AsrFilterData *)data;
	uint32_t argb = (uint32_t)obs_data_get_int(settings, "color");
	d->argb = argb;
	ChannelRegistry::instance().set_color(d->channel_id, argb);

	const char *l = obs_data_get_string(settings, "label");
	if (l && *l) {
		std::string label(l);
		if (label != d->label) {
			d->label = label;
			ChannelRegistry::instance().set_label(d->channel_id, label);
		}
		d->pending_auto_label = false;
	} else {
		d->pending_auto_label = true;
	}

	std::string lang = obs_data_get_string(settings, "lang");
	if (lang.empty())
		lang = "ru";
	if (d->worker) {
		d->worker->set_lang(lang);
		d->worker->set_clear_after((int)obs_data_get_int(settings, "clear_after"));
	}
}

struct obs_audio_data *filter_audio(void *data, struct obs_audio_data *audio)
{
	auto *d = (AsrFilterData *)data;
	if (d->pending_auto_label.load() && d->source) {
		obs_source_t *parent = obs_filter_get_parent(d->source);
		const char *pn = parent ? obs_source_get_name(parent) : nullptr;
		if (pn && *pn) {
			d->pending_auto_label = false;
			ChannelRegistry::instance().set_label(d->channel_id, pn);
		}
	}
	if (d->worker && audio && audio->frames) {
		const float *planes[MAX_AV_PLANES] = {};
		for (uint32_t i = 0; i < d->channels && i < MAX_AV_PLANES; i++)
			planes[i] = (const float *)audio->data[i];
		d->worker->push_audio(audio->frames, planes, d->channels);
	}
	return audio; // pass-through, never modify the source audio
}

obs_properties_t *filter_get_properties(void *)
{
	obs_properties_t *props = obs_properties_create();

	obs_properties_add_list(props, "lang", obs_module_text("AsrFilter.Language"),
				OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	// Base model (en-ru-uk) + extra languages from models/other/languages.json.
	obs_property_t *lang = obs_properties_get(props, "lang");
	for (const ModelLang &l : catalog_all_languages()) {
		const std::string label = l.name + " (" + l.code + ")";
		obs_property_list_add_string(lang, label.c_str(), l.code.c_str());
	}

	obs_properties_add_color(props, "color", obs_module_text("AsrFilter.Color"));
	obs_properties_add_text(props, "label", obs_module_text("AsrFilter.Label"),
				OBS_TEXT_DEFAULT);

	obs_property_t *quality = obs_properties_add_list(
		props, "quality", obs_module_text("AsrFilter.Quality"), OBS_COMBO_TYPE_LIST,
		OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(quality, obs_module_text("AsrFilter.Quality.Accurate"), 1);
	obs_property_list_add_int(quality, obs_module_text("AsrFilter.Quality.Fast"), 0);

	obs_properties_add_int_slider(props, "clear_after",
				      obs_module_text("AsrFilter.ClearAfter"), 0, 60, 1);

	return props;
}

} // namespace

void register_asr_filter()
{
	static struct obs_source_info info = {};
	info.id = ASR_FILTER_ID;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_AUDIO; // audio filter (shown on audio-capable sources)
	info.get_name = filter_get_name;
	info.create = filter_create;
	info.destroy = filter_destroy;
	info.get_defaults = filter_get_defaults;
	info.get_properties = filter_get_properties;
	info.update = filter_update;
	info.filter_audio = filter_audio;
	obs_register_source(&info);
}
