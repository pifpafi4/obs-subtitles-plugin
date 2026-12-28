#include <obs-module.h>

#include "asr-filter.h"
#include "caption-source.h"
#include "obs-subtitles-plugin.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

bool obs_module_load(void)
{
	register_asr_filter();
	register_caption_source();
	blog(LOG_INFO, "[obs-subtitles] plugin loaded v%s", PLUGIN_VERSION_STRING);
	return true;
}

void obs_module_unload(void)
{
	blog(LOG_INFO, "[obs-subtitles] plugin unloaded");
}
