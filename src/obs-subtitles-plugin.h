#pragma once
// Common declarations for the OBS Subtitles (TinyASR) plugin.
#include <cstdint>
#include <string>

#define PLUGIN_NAME "obs-subtitles-plugin"
#define PLUGIN_VERSION_STRING "0.1.0"

#define ASR_FILTER_ID "obs_subtitles_asr_filter"
#define CAPTION_SOURCE_ID "obs_subtitles_caption_source"

// One recognized word (with "join" == attached to the previous word).
struct SubWord {
	std::string text;
	bool join = false;
};

// A color as OBS stores it (ABGR int: 0xAABBGGRR — red in the low byte;
// see shared/properties-view/properties-view.cpp color_to_int()).
struct SubColor {
	uint8_t a, r, g, b;
};

inline SubColor sub_color_unpack(uint32_t argb)
{
	SubColor c;
	c.a = (uint8_t)(argb >> 24);
	c.r = (uint8_t)(argb >> 0);
	c.g = (uint8_t)(argb >> 8);
	c.b = (uint8_t)(argb >> 16);
	return c;
}

inline uint32_t sub_color_pack(const SubColor &c)
{
	return ((uint32_t)c.a << 24) | ((uint32_t)c.b << 16) | ((uint32_t)c.g << 8) |
	       (uint32_t)c.r;
}
