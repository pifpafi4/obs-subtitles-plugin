#pragma once
// Rasterizes UTF-8 subtitle text into an RGBA bitmap using stb_truetype.
// The bitmap is premultiplied-alpha (the convention libobs expects).

#include <cstdint>
#include <string>
#include <vector>

struct TextBitmap {
	uint32_t width = 0;
	uint32_t height = 0;
	std::vector<uint8_t> rgba; // width * height * 4, premultiplied RGBA
};

// Visual style of a subtitle box.
struct TextStyle {
	std::string font_path;
	float font_size_px = 48.0f;
	uint32_t fg_argb = 0xFFFFFFFF;    // text color
	bool show_bg = true;
	uint32_t bg_argb = 0xCC000000;    // background box color
	float padding = 10.0f;            // inner padding of the box
	uint32_t box_width = 1100;        // fixed bitmap width
	uint32_t box_height = 220;        // fixed bitmap height (text is clipped)
	uint32_t corner_radius = 16;      // rounded-corner radius (0 = rectangle)
	uint32_t border_width = 0;        // border stroke thickness (0 = none)
	uint32_t border_argb = 0xFFFFFFFF; // border color
};

// Build a subtitle bitmap inside a fixed box of style.box_width x style.box_height:
//   * text is word-wrapped to box_width - 2*padding; only the last lines that
//     fit into the box height are shown (older lines scroll out of view),
//   * the text block is vertically centered,
//   * empty text -> a fully transparent bitmap of the box size (so the source
//     keeps a stable, selectable size),
//   * the background (rounded corners / border) fills the box when show_bg
//     and the text is non-empty.
// Returns false only if the font cannot be loaded.
bool text_render_build(const std::string &utf8_text, const TextStyle &style, TextBitmap &out);
