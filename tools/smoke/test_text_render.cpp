// Standalone visual test for text_render_build (no OBS dependency).
// Writes raw premultiplied RGBA dumps; tools/smoke/raw_to_png.py renders them
// over a checkerboard to PNG for inspection.
#include <stdio.h>
#include <string>

#include "text-render.h"

static void dump(const char *name, const TextBitmap &b)
{
	std::string p = std::string(name) + ".raw";
	FILE *f = fopen(p.c_str(), "wb");
	fwrite(&b.width, 4, 1, f);
	fwrite(&b.height, 4, 1, f);
	fwrite(b.rgba.data(), 1, b.rgba.size(), f);
	fclose(f);
	printf("%s: %ux%u\n", name, b.width, b.height);
}

int main()
{
	TextStyle st;
	st.font_path = "C:/Windows/Fonts/segoeui.ttf";
	st.font_size_px = 48.0f;
	st.padding = 10;
	st.box_width = 1100;
	st.box_height = 220;
	st.corner_radius = 24;
	st.border_width = 0;
	st.bg_argb = 0xCC000000;
	st.fg_argb = 0xFFFFFFFF;

	TextBitmap b;

	text_render_build("Привет, это тест субтитров", st, b);
	dump("out_short", b);

	std::string longtext =
		"Это очень длинный текст, который не помещается в блок. "
		"Он должен переноситься по словам и показывать только последние строки, "
		"которые влезают в высоту блока. Старые строки уезжают вверх. "
		"Раз два три четыре пять шесть семь восемь девять десять.";
	text_render_build(longtext, st, b);
	dump("out_long", b);

	TextStyle st2 = st;
	st2.corner_radius = 40;
	st2.border_width = 6;
	st2.border_argb = 0xFF6EE7B7;
	st2.bg_argb = 0xCC1E293B;
	text_render_build("Скруглённые углы и обводка", st2, b);
	dump("out_styled", b);

	text_render_build("", st, b);
	dump("out_empty", b);
	return 0;
}
