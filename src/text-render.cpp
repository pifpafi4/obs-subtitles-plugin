#include "text-render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "obs-subtitles-plugin.h"

namespace {

// Decode UTF-8 into Unicode codepoints. Invalid bytes become U+FFFD.
std::vector<uint32_t> utf8_to_codepoints(const std::string &s)
{
	std::vector<uint32_t> out;
	const unsigned char *p = (const unsigned char *)s.data();
	size_t n = s.size();
	size_t i = 0;
	while (i < n) {
		unsigned char c = p[i];
		uint32_t cp = 0xFFFD;
		size_t len = 1;
		if (c < 0x80) {
			cp = c;
		} else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
			cp = ((c & 0x1F) << 6) | (p[i + 1] & 0x3F);
			len = 2;
		} else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
			cp = ((c & 0x0F) << 12) | ((p[i + 1] & 0x3F) << 6) | (p[i + 2] & 0x3F);
			len = 3;
		} else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
			cp = ((c & 0x07) << 18) | ((p[i + 1] & 0x3F) << 12) |
			     ((p[i + 2] & 0x3F) << 6) | (p[i + 3] & 0x3F);
			len = 4;
		}
		out.push_back(cp);
		i += len;
	}
	return out;
}

float codepoint_advance(stbtt_fontinfo *font, float scale, uint32_t cp, uint32_t prev)
{
	int adv = 0, lsb = 0;
	stbtt_GetCodepointHMetrics(font, (int)cp, &adv, &lsb);
	float w = adv * scale;
	if (prev)
		w += stbtt_GetCodepointKernAdvance(font, (int)prev, (int)cp) * scale;
	return w;
}

float measure_line(stbtt_fontinfo *font, float scale, const std::vector<uint32_t> &line)
{
	float w = 0;
	uint32_t prev = 0;
	for (uint32_t cp : line) {
		w += codepoint_advance(font, scale, cp, prev);
		prev = cp;
	}
	return w;
}

// Convert a straight-alpha color to premultiplied bytes.
void premultiply(const SubColor &c, uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &a)
{
	a = c.a;
	r = (uint8_t)((c.r * c.a + 127) / 255);
	g = (uint8_t)((c.g * c.a + 127) / 255);
	b = (uint8_t)((c.b * c.a + 127) / 255);
}

// Source-over blend of a premultiplied src pixel onto dst.
inline void blend_px(uint8_t *dst, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa)
{
	uint32_t inv = 255 - sa;
	dst[0] = (uint8_t)(sr + (dst[0] * inv + 127) / 255);
	dst[1] = (uint8_t)(sg + (dst[1] * inv + 127) / 255);
	dst[2] = (uint8_t)(sb + (dst[2] * inv + 127) / 255);
	dst[3] = (uint8_t)(sa + (dst[3] * inv + 127) / 255);
}

inline float clamp01(float v)
{
	return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// Anti-aliased coverage of a rounded rectangle centered at the origin with
// half-extents (hw, hh) and corner radius r, at point (px, py).
inline float round_rect_coverage(float px, float py, float hw, float hh, float r)
{
	if (r < 0.0f)
		r = 0.0f;
	float max_r = hw < hh ? hw : hh;
	if (r > max_r)
		r = max_r;
	float qx = fabsf(px) - (hw - r);
	float qy = fabsf(py) - (hh - r);
	float ax = qx > 0.0f ? qx : 0.0f;
	float ay = qy > 0.0f ? qy : 0.0f;
	float d = sqrtf(ax * ax + ay * ay) + (qx > qy ? qx : qy) - r;
	// signed distance: negative inside; 1px wide anti-aliased edge
	return clamp01(0.5f - d);
}

} // namespace

bool text_render_build(const std::string &utf8_text, const TextStyle &style, TextBitmap &out)
{
	out.width = out.height = 0;
	out.rgba.clear();

	uint32_t box_width = style.box_width < 16 ? 16 : style.box_width;
	uint32_t box_height = style.box_height < 8 ? 8 : style.box_height;
	float font_size_px = style.font_size_px < 1.0f ? 1.0f : style.font_size_px;
	float pad = style.padding < 0.0f ? 0.0f : style.padding;

	// Empty text: a transparent box of the configured size keeps the source
	// selectable/positionable and hidden until speech arrives.
	if (utf8_text.empty()) {
		out.width = box_width;
		out.height = box_height;
		out.rgba.assign((size_t)box_width * box_height * 4, 0);
		return true;
	}

	FILE *f = fopen(style.font_path.c_str(), "rb");
	if (!f)
		return false;
	fseek(f, 0, SEEK_END);
	long fsize = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (fsize <= 0) {
		fclose(f);
		return false;
	}
	std::vector<unsigned char> font_data((size_t)fsize);
	if (fread(font_data.data(), 1, font_data.size(), f) != font_data.size()) {
		fclose(f);
		return false;
	}
	fclose(f);

	stbtt_fontinfo font;
	int offset = stbtt_GetFontOffsetForIndex(font_data.data(), 0);
	if (offset < 0 || !stbtt_InitFont(&font, font_data.data(), offset))
		return false;

	float scale = stbtt_ScaleForPixelHeight(&font, font_size_px);
	int ascent_i, descent_i, linegap_i;
	stbtt_GetFontVMetrics(&font, &ascent_i, &descent_i, &linegap_i);
	float ascent = ascent_i * scale;
	float descent = descent_i * scale; // negative
	float line_h = (ascent - descent + linegap_i * scale) * 1.08f;
	if (line_h < font_size_px)
		line_h = font_size_px * 1.2f;

	float space_w = codepoint_advance(&font, scale, ' ', 0);

	float wrap_w = (float)box_width - 2.0f * pad;
	if (wrap_w < 16.0f)
		wrap_w = 16.0f;

	// --- Split text into paragraphs/words, wrap to wrap_w ---
	std::vector<uint32_t> all = utf8_to_codepoints(utf8_text);
	std::vector<std::vector<uint32_t>> paragraphs(1);
	for (uint32_t cp : all) {
		if (cp == '\n') {
			paragraphs.emplace_back();
		} else if (cp == '\r') {
			continue;
		} else {
			paragraphs.back().push_back(cp);
		}
	}

	std::vector<std::vector<uint32_t>> lines;

	for (auto &para : paragraphs) {
		std::vector<std::vector<uint32_t>> words;
		std::vector<uint32_t> cur;
		for (uint32_t cp : para) {
			if (cp == ' ' || cp == '\t') {
				if (!cur.empty()) {
					words.push_back(cur);
					cur.clear();
				}
			} else {
				cur.push_back(cp);
			}
		}
		if (!cur.empty())
			words.push_back(cur);

		if (words.empty()) {
			lines.emplace_back(); // preserve blank line
			continue;
		}

		// hard-split any word wider than wrap_w
		std::vector<std::vector<uint32_t>> pieces;
		for (auto &w : words) {
			if (measure_line(&font, scale, w) <= wrap_w) {
				pieces.push_back(std::move(w));
				continue;
			}
			std::vector<uint32_t> piece;
			float pw = 0;
			uint32_t prev = 0;
			for (uint32_t cp : w) {
				float aw = codepoint_advance(&font, scale, cp, prev);
				if (!piece.empty() && pw + aw > wrap_w) {
					pieces.push_back(piece);
					piece.clear();
					pw = 0;
					prev = 0;
					aw = codepoint_advance(&font, scale, cp, 0);
				}
				piece.push_back(cp);
				pw += aw;
				prev = cp;
			}
			if (!piece.empty())
				pieces.push_back(std::move(piece));
		}

		// greedy fill
		std::vector<uint32_t> line;
		float line_w = 0;
		for (size_t wi = 0; wi < pieces.size(); wi++) {
			float ww = measure_line(&font, scale, pieces[wi]);
			if (line.empty()) {
				line = pieces[wi];
				line_w = ww;
			} else if (line_w + space_w + ww <= wrap_w) {
				line.push_back(' ');
				line.insert(line.end(), pieces[wi].begin(), pieces[wi].end());
				line_w = measure_line(&font, scale, line);
			} else {
				lines.push_back(std::move(line));
				line = pieces[wi];
				line_w = ww;
			}
		}
		if (!line.empty())
			lines.push_back(std::move(line));
	}

	// --- Show only the last lines that fit into the fixed box height ---
	float avail_h = (float)box_height - 2.0f * pad;
	if (avail_h < line_h)
		avail_h = line_h;
	size_t max_lines = (size_t)floorf(avail_h / line_h);
	if (max_lines < 1)
		max_lines = 1;
	if (lines.size() > max_lines)
		lines.erase(lines.begin(), lines.begin() + (long)(lines.size() - max_lines));

	float content_h = (float)lines.size() * line_h;

	uint32_t bw = box_width;
	uint32_t bh = box_height;

	out.width = bw;
	out.height = bh;
	out.rgba.assign((size_t)bw * bh * 4, 0);

	// --- Background box (rounded corners, optional border) ---
	if (style.show_bg) {
		SubColor bg = sub_color_unpack(style.bg_argb);
		uint8_t bgr, bgg, bgb, bga;
		premultiply(bg, bgr, bgg, bgb, bga);

		bool simple = style.corner_radius == 0 && style.border_width == 0;
		if (simple) {
			for (size_t i = 0; i < (size_t)bw * bh; i++) {
				uint8_t *px = &out.rgba[i * 4];
				px[0] = bgr;
				px[1] = bgg;
				px[2] = bgb;
				px[3] = bga;
			}
		} else {
			float hw = (float)bw * 0.5f;
			float hh = (float)bh * 0.5f;
			float r = (float)style.corner_radius;
			float border = (float)style.border_width;

			SubColor bc = sub_color_unpack(style.border_argb);
			uint8_t bcr, bcg, bcb, bca;
			premultiply(bc, bcr, bcg, bcb, bca);

			for (uint32_t y = 0; y < bh; y++) {
				float py = (float)y + 0.5f - hh;
				for (uint32_t x = 0; x < bw; x++) {
					float px = (float)x + 0.5f - hw;
					float cov_bg = round_rect_coverage(px, py, hw, hh, r);
					if (cov_bg <= 0.0f)
						continue;
					uint8_t *dst = &out.rgba[((size_t)y * bw + x) * 4];

					// background fill
					uint8_t sa = (uint8_t)(((uint32_t)bga * (uint32_t)(cov_bg * 255.0f + 0.5f) +
								127) / 255);
					uint8_t sr = (uint8_t)(((uint32_t)bgr * sa + 127) / 255);
					uint8_t sg = (uint8_t)(((uint32_t)bgg * sa + 127) / 255);
					uint8_t sb = (uint8_t)(((uint32_t)bgb * sa + 127) / 255);
					blend_px(dst, sr, sg, sb, sa);

					// border ring = outer coverage - inner coverage
					if (border > 0.0f) {
						float cov_in = round_rect_coverage(px, py, hw - border,
										   hh - border, r - border);
						float ring = clamp01(cov_bg - cov_in);
						if (ring > 0.0f) {
							uint8_t ta = (uint8_t)(((uint32_t)bca *
										(uint32_t)(ring * 255.0f + 0.5f) +
										127) / 255);
							uint8_t tr = (uint8_t)(((uint32_t)bcr * ta + 127) / 255);
							uint8_t tg = (uint8_t)(((uint32_t)bcg * ta + 127) / 255);
							uint8_t tb = (uint8_t)(((uint32_t)bcb * ta + 127) / 255);
							blend_px(dst, tr, tg, tb, ta);
						}
					}
				}
			}
		}
	}

	// Vertical centering of the visible text block inside the box.
	float block_top = (float)(bh - content_h) * 0.5f;
	if (block_top < 0.0f)
		block_top = 0.0f;

	SubColor fg = sub_color_unpack(style.fg_argb);

	for (size_t li = 0; li < lines.size(); li++) {
		auto &line = lines[li];
		float lw = measure_line(&font, scale, line);
		float pen_f = ((float)bw - lw) * 0.5f; // center horizontally
		int baseline = (int)roundf(block_top + ascent + (float)li * line_h);

		uint32_t prev = 0;
		for (uint32_t cp : line) {
			float adv = codepoint_advance(&font, scale, cp, prev);
			if (cp != ' ') {
				int gw = 0, gh = 0, xoff = 0, yoff = 0;
				unsigned char *gb = stbtt_GetCodepointBitmap(
					&font, scale, scale, (int)cp, &gw, &gh, &xoff, &yoff);
				if (gb) {
					int gx = (int)roundf(pen_f) + xoff;
					int gy = baseline + yoff;
					for (int yy = 0; yy < gh; yy++) {
						int py = gy + yy;
						if (py < 0 || py >= (int)bh)
							continue;
						for (int xx = 0; xx < gw; xx++) {
							unsigned char cov = gb[yy * gw + xx];
							if (!cov)
								continue;
							int px_i = gx + xx;
							if (px_i < 0 || px_i >= (int)bw)
								continue;
							uint8_t sa = (uint8_t)(((uint32_t)fg.a * cov + 127) / 255);
							uint8_t sr = (uint8_t)(((uint32_t)fg.r * sa + 127) / 255);
							uint8_t sg = (uint8_t)(((uint32_t)fg.g * sa + 127) / 255);
							uint8_t sb = (uint8_t)(((uint32_t)fg.b * sa + 127) / 255);
							uint8_t *dst =
								&out.rgba[((size_t)py * bw + px_i) * 4];
							blend_px(dst, sr, sg, sb, sa);
						}
					}
					stbtt_FreeBitmap(gb, nullptr);
				}
			}
			pen_f += adv;
			prev = cp;
		}
	}

	return true;
}
