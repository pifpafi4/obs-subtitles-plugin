// Smoke test for the tinyasr C API: loads the ru model, creates a session,
// feeds silence, prints the JSON events. Verifies linking + runtime before
// the OBS plugin work. Not shipped with the plugin.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>
#include "tinyasr.h"

static double now(void) { return (double)clock() / (double)CLOCKS_PER_SEC; }

int main(int argc, char **argv)
{
	const char *model = argc > 1 ? argv[1] : "models_test/en-ru-uk.tzf";
	const char *vad = argc > 2 ? argv[2] : "models_test/silero_vad.onnx";

	printf("tinyasr_version() = %u\n", tinyasr_version());

	char err[512] = {0};
	tinyasr_models *m = tinyasr_load_file(model, vad, err, sizeof(err));
	if (!m) {
		fprintf(stderr, "tinyasr_load_file failed: %s\n", err);
		return 1;
	}
	printf("langs: ");
	uint32_t n = tinyasr_lang_count(m);
	for (uint32_t i = 0; i < n; i++)
		printf("%s%s", tinyasr_lang(m, i), i + 1 < n ? "," : "");
	printf("  (count=%u, chunk_ms=%u)\n", n, tinyasr_chunk_ms(m));
	tinyasr_set_threads(m, 2);

	// Create a session for Russian.
	tinyasr_session *s = tinyasr_session_new(m, "ru", now, 0, 0, err, sizeof(err));
	if (!s) {
		fprintf(stderr, "tinyasr_session_new failed: %s\n", err);
		tinyasr_free(m);
		return 1;
	}
	printf("session lang: %s\n", tinyasr_session_lang(s));

	// Feed one second of silence.
	float buf[16000] = {0};
	const char *json = tinyasr_session_push(s, buf, 16000);
	printf("push(1s silence): %s\n", json ? json : "(null)");

	// Feed a short beep to exercise a bit of the front-end.
	for (int i = 0; i < 4800; i++)
		buf[i] = 0.1f * (float)sin(2.0 * 3.14159265 * 440.0 * i / 16000.0);
	json = tinyasr_session_push(s, buf, 4800);
	printf("push(0.3s 440Hz): %s\n", json ? json : "(null)");

	json = tinyasr_session_finish(s);
	printf("finish: %s\n", json ? json : "(null)");

	tinyasr_session_free(s);
	tinyasr_free(m);
	printf("SMOKE OK\n");
	return 0;
}
