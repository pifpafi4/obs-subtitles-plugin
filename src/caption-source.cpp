#include "caption-source.h"

#include <obs-module.h>
#include <graphics/graphics.h>

#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "json.hpp"
#include "channel-registry.h"
#include "font-lookup.h"
#include "obs-subtitles-plugin.h"
#include "text-render.h"

namespace {

struct CaptionData {
	// Settings: written by create/update (UI thread), read by the video thread
	// when rebuilding — all access goes through mtx.
	std::mutex mtx;
	uint64_t channel_id_setting = 0; // 0 = auto (first available channel)
	std::string font_path = "C:/Windows/Fonts/segoeui.ttf";
	float font_size = 48.0f;
	uint32_t fg_argb = 0xFFFFFFFF;
	bool show_bg = true;
	uint32_t bg_argb = 0xCC000000;
	float padding = 10.0f;
	uint32_t box_width = 1100;
	uint32_t box_height = 220;
	uint32_t corner_radius = 16;
	uint32_t border_width = 0;
	uint32_t border_argb = 0xFFFFFFFF;

	// Video-thread state (video_tick and video_render run on the same thread).
	uint64_t resolved_channel = 0;
	uint64_t last_generation = UINT64_MAX;
	gs_texture_t *tex = nullptr;

	// Read by get_width/get_height from another thread -> atomics.
	std::atomic<uint32_t> tex_w{0};
	std::atomic<uint32_t> tex_h{0};
	std::atomic<bool> dirty{true};
};

const char *caption_get_name(void *)
{
	return obs_module_text("CaptionSource.Name");
}

void caption_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "channel", 0);
	// OBS font properties are obs_data sub-objects: {face, style, size, flags}.
	{
		obs_data_t *font = obs_data_create();
		obs_data_set_string(font, "face", "Segoe UI");
		obs_data_set_string(font, "style", "Regular");
		obs_data_set_int(font, "size", 36);
		obs_data_set_int(font, "flags", 0);
		obs_data_set_default_obj(settings, "font", font);
		obs_data_release(font);
	}
	obs_data_set_default_int(settings, "color", 0xFFFFFFFF);
	obs_data_set_default_bool(settings, "bg_enabled", true);
	obs_data_set_default_int(settings, "bg_color", 0xCC000000);
	obs_data_set_default_int(settings, "padding", 10);
	obs_data_set_default_int(settings, "width", 1100);
	obs_data_set_default_int(settings, "height", 220);
	obs_data_set_default_int(settings, "corner_radius", 16);
	obs_data_set_default_int(settings, "border_width", 0);
	obs_data_set_default_int(settings, "border_color", 0xFFFFFFFF);
}

void caption_apply_settings(CaptionData *d, obs_data_t *settings)
{
	uint64_t channel = (uint64_t)obs_data_get_int(settings, "channel");
	uint32_t fg = (uint32_t)obs_data_get_int(settings, "color");
	bool show_bg = obs_data_get_bool(settings, "bg_enabled");
	uint32_t bg = (uint32_t)obs_data_get_int(settings, "bg_color");
	float pad = (float)obs_data_get_int(settings, "padding");
	int w = (int)obs_data_get_int(settings, "width");
	int h = (int)obs_data_get_int(settings, "height");
	int cr = (int)obs_data_get_int(settings, "corner_radius");
	int border_w = (int)obs_data_get_int(settings, "border_width");
	uint32_t border_c = (uint32_t)obs_data_get_int(settings, "border_color");
	if (w < 16)
		w = 1100;
	if (h < 8)
		h = 220;
	if (cr < 0)
		cr = 0;
	if (border_w < 0)
		border_w = 0;

	std::string path;
	float size = 48.0f;
	// Font settings come as an obs_data sub-object {face, style, size, flags}.
	obs_data_t *fo = obs_data_get_obj(settings, "font");
	if (fo) {
		const char *face = obs_data_get_string(fo, "face");
		const char *style = obs_data_get_string(fo, "style");
		const std::string face_s = (face && *face) ? std::string(face) : std::string("Segoe UI");
		const std::string style_l = style ? std::string(style) : std::string();
		int flags = (int)obs_data_get_int(fo, "flags");
		int size_pt = (int)obs_data_get_int(fo, "size");
		obs_data_release(fo);
		// 0 / unset -> default size; 1..9 pt are real values.
		if (size_pt < 1)
			size_pt = 36;

		bool bold = (flags & OBS_FONT_BOLD) || style_l.find("Bold") != std::string::npos;
		bool italic = (flags & OBS_FONT_ITALIC) || style_l.find("Italic") != std::string::npos;
		path = resolve_font_file(face_s, bold, italic);
		if (!path.empty()) {
			// OBS font size is in points; convert to pixels at 96 DPI.
			size = (float)size_pt * 96.0f / 72.0f;
		}
	}
	if (path.empty())
		path = "C:/Windows/Fonts/segoeui.ttf";
	if (size < 1.0f)
		size = 1.0f;

	{
		std::lock_guard<std::mutex> lk(d->mtx);
		d->channel_id_setting = channel;
		d->fg_argb = fg;
		d->show_bg = show_bg;
		d->bg_argb = bg;
		d->padding = pad;
		d->box_width = (uint32_t)w;
		d->box_height = (uint32_t)h;
		d->corner_radius = (uint32_t)cr;
		d->border_width = (uint32_t)border_w;
		d->border_argb = border_c;
		d->font_path = std::move(path);
		d->font_size = size;
	}
	// NOTE: do not touch tex_w/tex_h here — they mirror the *actual* current
	// texture size and are updated by caption_rebuild_texture (which recreates
	// the texture when the size changes). The rebuild is scheduled via dirty.
	d->dirty.store(true);
}

void *caption_create(obs_data_t *settings, obs_source_t *)
{
	auto *d = new CaptionData();
	d->resolved_channel = 0;
	d->last_generation = UINT64_MAX;
	caption_apply_settings(d, settings);
	// Before the first render there is no texture yet; report the configured
	// box size so the source is selectable/positionable right away.
	{
		std::lock_guard<std::mutex> lk(d->mtx);
		d->tex_w.store(d->box_width);
		d->tex_h.store(d->box_height);
	}
	d->dirty.store(true);
	return d;
}

void caption_destroy(void *data)
{
	auto *d = (CaptionData *)data;
	if (d->tex) {
		obs_enter_graphics();
		gs_texture_destroy(d->tex);
		obs_leave_graphics();
		d->tex = nullptr;
	}
	delete d;
}

void caption_update(void *data, obs_data_t *settings)
{
	caption_apply_settings((CaptionData *)data, settings);
}

uint32_t caption_get_width(void *data)
{
	return ((CaptionData *)data)->tex_w.load();
}

uint32_t caption_get_height(void *data)
{
	return ((CaptionData *)data)->tex_h.load();
}

// Resolve which channel this source displays (explicit or first available).
uint64_t caption_resolve_channel(uint64_t setting)
{
	ChannelRegistry &reg = ChannelRegistry::instance();
	if (setting && reg.has(setting))
		return setting;
	return reg.first();
}

void caption_video_tick(void *data, float)
{
	auto *d = (CaptionData *)data;
	uint64_t setting;
	{
		std::lock_guard<std::mutex> lk(d->mtx);
		setting = d->channel_id_setting;
	}
	uint64_t ch = caption_resolve_channel(setting);
	if (ch != d->resolved_channel) {
		d->resolved_channel = ch;
		d->last_generation = UINT64_MAX;
		d->dirty.store(true);
	}
	if (ch) {
		uint64_t gen = ChannelRegistry::instance().generation(ch);
		if (gen != d->last_generation) {
			d->last_generation = gen;
			d->dirty.store(true);
		}
	}
}

// Rebuilds the texture from the current channel text (called on the video
// thread from video_render, with the graphics context held).
void caption_rebuild_texture(CaptionData *d)
{
	// Snapshot settings under the lock.
	TextStyle style;
	{
		std::lock_guard<std::mutex> lk(d->mtx);
		style.font_path = d->font_path;
		style.font_size_px = d->font_size;
		style.padding = d->padding;
		style.fg_argb = d->fg_argb;
		style.bg_argb = d->bg_argb;
		style.show_bg = d->show_bg;
		style.box_width = d->box_width;
		style.box_height = d->box_height;
		style.corner_radius = d->corner_radius;
		style.border_width = d->border_width;
		style.border_argb = d->border_argb;
	}

	ChannelRegistry::Snapshot snap;
	bool has = d->resolved_channel && ChannelRegistry::instance().get(d->resolved_channel, snap);
	std::string text = has ? snap.text : std::string();

	TextBitmap bmp;
	bool ok = text_render_build(text, style, bmp);
	if (!ok) {
		blog(LOG_WARNING, "[obs-subtitles] text_render_build failed (font '%s')",
		     style.font_path.c_str());
		// Fall back to an empty (transparent) box so the source stays usable.
		text_render_build(std::string(), style, bmp);
	}

	uint32_t out_w = bmp.width;
	uint32_t out_h = bmp.height;
	if (!out_w || !out_h) {
		if (d->tex) {
			gs_texture_destroy(d->tex);
			d->tex = nullptr;
		}
		d->tex_w.store(0);
		d->tex_h.store(0);
		return;
	}

	if (d->tex && (d->tex_w.load() != out_w || d->tex_h.load() != out_h)) {
		gs_texture_destroy(d->tex);
		d->tex = nullptr;
	}
	if (!d->tex)
		d->tex = gs_texture_create(out_w, out_h, GS_RGBA, 1, nullptr, GS_DYNAMIC);
	if (d->tex) {
		gs_texture_set_image(d->tex, bmp.rgba.data(), out_w * 4, false);
		d->tex_w.store(out_w);
		d->tex_h.store(out_h);
	}
}

void caption_video_render(void *data, gs_effect_t *)
{
	auto *d = (CaptionData *)data;
	if (d->dirty.exchange(false))
		caption_rebuild_texture(d);
	if (!d->tex)
		return;

	gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	if (!effect)
		return;
	gs_technique_t *tech = gs_effect_get_technique(effect, "Draw");
	if (!tech)
		return;

	gs_technique_begin(tech);
	gs_technique_begin_pass(tech, 0);
	gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), d->tex);
	gs_draw_sprite(d->tex, 0, 0, 0);
	gs_technique_end_pass(tech);
	gs_technique_end(tech);
}

// ---- Channel picker property ------------------------------------------------

bool caption_channel_modified(obs_properties_t *props, obs_property_t *, obs_data_t *)
{
	obs_property_t *list = obs_properties_get(props, "channel");
	if (!list)
		return true;
	obs_property_list_clear(list);
	obs_property_list_add_int(list, obs_module_text("CaptionSource.Channel.Auto"), 0);
	std::vector<std::pair<uint64_t, std::string>> chans;
	ChannelRegistry::instance().list(chans);
	for (auto &c : chans)
		obs_property_list_add_int(list, c.second.c_str(), (long long)c.first);
	return true;
}

obs_properties_t *caption_get_properties(void *)
{
	obs_properties_t *props = obs_properties_create();

	obs_property_t *ch = obs_properties_add_list(
		props, "channel", obs_module_text("CaptionSource.Channel"), OBS_COMBO_TYPE_LIST,
		OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(ch, obs_module_text("CaptionSource.Channel.Auto"), 0);
	{
		std::vector<std::pair<uint64_t, std::string>> chans;
		ChannelRegistry::instance().list(chans);
		for (auto &c : chans)
			obs_property_list_add_int(ch, c.second.c_str(), (long long)c.first);
	}
	obs_property_set_modified_callback(ch, caption_channel_modified);

	obs_properties_add_font(props, "font", obs_module_text("CaptionSource.Font"));
	obs_properties_add_color(props, "color", obs_module_text("CaptionSource.Color"));
	obs_properties_add_bool(props, "bg_enabled", obs_module_text("CaptionSource.BgEnabled"));
	obs_properties_add_color(props, "bg_color", obs_module_text("CaptionSource.BgColor"));
	obs_properties_add_int_slider(props, "corner_radius",
				      obs_module_text("CaptionSource.CornerRadius"), 0, 200, 1);
	obs_properties_add_int_slider(props, "border_width",
				      obs_module_text("CaptionSource.BorderWidth"), 0, 40, 1);
	obs_properties_add_color(props, "border_color",
				 obs_module_text("CaptionSource.BorderColor"));
	obs_properties_add_int_slider(props, "padding", obs_module_text("CaptionSource.Padding"),
				      0, 80, 1);
	obs_properties_add_int(props, "width", obs_module_text("CaptionSource.Width"), 100, 4000,
			       10);
	obs_properties_add_int(props, "height", obs_module_text("CaptionSource.Height"), 40, 2160,
			       10);
	return props;
}

} // namespace

void register_caption_source()
{
	static struct obs_source_info info = {};
	info.id = CAPTION_SOURCE_ID;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
	info.get_name = caption_get_name;
	info.create = caption_create;
	info.destroy = caption_destroy;
	info.get_width = caption_get_width;
	info.get_height = caption_get_height;
	info.get_defaults = caption_get_defaults;
	info.get_properties = caption_get_properties;
	info.update = caption_update;
	info.video_tick = caption_video_tick;
	info.video_render = caption_video_render;
	obs_register_source(&info);
}
