// Correct WAV reader (walk RIFF chunks) + tinyasr ru session, prints the
// transcript. This replaces the buggy fixed-offset reader.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <time.h>
#include <math.h>
#include <vector>
#include "tinyasr.h"

static double now(void) { return (double)clock() / (double)CLOCKS_PER_SEC; }

static bool read_wav(const char *path, std::vector<float> &mono, uint32_t &rate)
{
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	long fsize = ftell(f);
	fseek(f, 0, SEEK_SET);
	std::vector<uint8_t> buf(fsize);
	if (fread(buf.data(), 1, buf.size(), f) != (size_t)fsize) { fclose(f); return false; }
	fclose(f);

	if (buf.size() < 12 || memcmp(buf.data(), "RIFF", 4) || memcmp(buf.data() + 8, "WAVE", 4))
		return false;

	uint32_t ch = 0, bits = 0;
	bool have_fmt = false, have_data = false;
	size_t pos = 12;
	while (pos + 8 <= buf.size()) {
		char id[5] = {0};
		memcpy(id, buf.data() + pos, 4);
		uint32_t size = *(uint32_t *)(buf.data() + pos + 4);
		size_t body = pos + 8;
		if (memcmp(id, "fmt ", 4) == 0 && body + size <= buf.size()) {
			have_fmt = true;
			uint16_t fmt = *(uint16_t *)(buf.data() + body);
			ch = *(uint16_t *)(buf.data() + body + 2);
			rate = *(uint32_t *)(buf.data() + body + 4);
			bits = *(uint16_t *)(buf.data() + body + 14);
			if (fmt != 1) return false;          // PCM only
		} else if (memcmp(id, "data", 4) == 0) {
			have_data = true;
			uint8_t *d = buf.data() + body;
			uint32_t bytes = size < (uint32_t)(buf.size() - body) ? size : (uint32_t)(buf.size() - body);
			mono.clear();
			mono.reserve(bytes / 2 / (ch ? ch : 1));
			uint32_t nsmp = bytes / (bits / 8);
			for (uint32_t i = 0; i < nsmp; i += ch) {
				int16_t v = *(int16_t *)(d + i * (bits / 8));
				mono.push_back(v / 32768.0f);
			}
		}
		pos = body + size + (size & 1);          // chunks are word-aligned
	}
	if (!have_fmt || !have_data || ch == 0) return false;
	return true;
}

int main(int argc, char **argv)
{
	if (argc < 4) { fprintf(stderr, "usage: smoke_wav <model.tzf> <vad.onnx> <audio.wav>\n"); return 2; }
	std::vector<float> mono;
	uint32_t rate = 0;
	if (!read_wav(argv[3], mono, rate)) { fprintf(stderr, "bad wav\n"); return 2; }

	// resample mono -> 16 kHz (linear, test-only)
	std::vector<float> out16;
	size_t n = (size_t)(mono.size() * 16000.0 / rate);
	out16.reserve(n);
	for (size_t i = 0; i < n; i++) {
		double src = i * (double)rate / 16000.0;
		size_t i0 = (size_t)src, i1 = i0 + 1 < mono.size() ? i0 + 1 : i0;
		double frac = src - i0;
		out16.push_back((float)(mono[i0] * (1.0 - frac) + mono[i1] * frac));
	}
	printf("wav: rate=%u mono_samples=%zu -> %.2f s @16k\n", rate, mono.size(), out16.size() / 16000.0);

	char err[512] = {0};
	tinyasr_models *m = tinyasr_load_file(argv[1], argv[2], err, sizeof(err));
	if (!m) { fprintf(stderr, "load failed: %s\n", err); return 1; }
	tinyasr_set_threads(m, 4);
	tinyasr_session *s = tinyasr_session_new(m, "ru", now, 1, 1, err, sizeof(err));
	if (!s) { fprintf(stderr, "session failed: %s\n", err); return 1; }

	uint32_t chunk = tinyasr_chunk_ms(m);
	size_t chunk_n = (size_t)(chunk * 16u);
	size_t off = 0;
	double t0 = (double)clock() / CLOCKS_PER_SEC;
	while (off < out16.size()) {
		size_t c = out16.size() - off < chunk_n ? out16.size() - off : chunk_n;
		const char *json = tinyasr_session_push(s, out16.data() + off, c);
		printf("  #%zu %s\n", off / chunk_n, json ? json : "(null)");
		off += c;
	}
	printf("== finish (%.1f s wall) ==\n", (double)clock() / CLOCKS_PER_SEC - t0);
	const char *jf = tinyasr_session_finish(s);
	printf("  %s\n", jf ? jf : "(null)");

	tinyasr_session_free(s);
	tinyasr_free(m);
	printf("DONE\n");
	return 0;
}
