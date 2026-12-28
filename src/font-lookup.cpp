#include "font-lookup.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include <windows.h>

namespace {

std::string to_lower(std::string s)
{
	for (char &c : s)
		c = (char)std::tolower((unsigned char)c);
	return s;
}

std::string wide_to_utf8(const wchar_t *w)
{
	if (!w || !*w)
		return "";
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	if (n <= 0)
		return "";
	std::string out((size_t)(n - 1), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w, -1, &out[0], n, nullptr, nullptr);
	return out;
}

// Strip a "(TrueType)"/"(OpenType)"/"(All res)" suffix from a registry value
// name, e.g. L"Segoe UI (TrueType)" -> "segoe ui".
std::string registry_face_base(const wchar_t *value_name)
{
	std::string s = wide_to_utf8(value_name);
	size_t paren = s.find(" (");
	if (paren != std::string::npos)
		s.resize(paren);
	return to_lower(s);
}

std::string normalize_font_path(const std::string &data)
{
	if (data.empty())
		return "";
	// Absolute path?
	if (data.size() >= 2 && data[1] == ':' ||
	    (data.size() >= 1 && (data[0] == '\\' || data[0] == '/'))) {
		// forward slashes are fine for fopen on Windows
		std::string p = data;
		std::replace(p.begin(), p.end(), '\\', '/');
		return p;
	}
	std::string p = "C:/Windows/Fonts/" + data;
	std::replace(p.begin(), p.end(), '\\', '/');
	return p;
}

} // namespace

std::string resolve_font_file(const std::string &face, bool bold, bool italic)
{
	if (face.empty())
		return "";

	const std::string want = to_lower(face);
	// Candidate registry base names in priority order.
	std::string cands[4];
	int nc = 0;
	{
		std::string base = want;
		if (bold && italic)
			base += " bold italic";
		else if (bold)
			base += " bold";
		else if (italic)
			base += " italic";
		cands[nc++] = base;
	}
	cands[nc++] = want;
	// Fallbacks for style mismatches.
	cands[nc++] = want + " regular";

	HKEY hk = nullptr;
	if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
			  L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", 0, KEY_READ,
			  &hk) != ERROR_SUCCESS)
		return "";

	std::string found;
	DWORD idx = 0;
	wchar_t nameBuf[512];
	wchar_t dataBuf[1024];
	for (;;) {
		DWORD nameLen = (DWORD)(sizeof(nameBuf) / sizeof(nameBuf[0]));
		DWORD dataLen = (DWORD)(sizeof(dataBuf));
		DWORD type = 0;
		LONG r = RegEnumValueW(hk, idx++, nameBuf, &nameLen, nullptr, &type, (LPBYTE)dataBuf,
				       &dataLen);
		if (r == ERROR_NO_MORE_ITEMS)
			break;
		if (r != ERROR_SUCCESS || type != REG_SZ)
			continue;

		std::string base = registry_face_base(nameBuf);
		for (int ci = 0; ci < nc && found.empty(); ci++) {
			if (base != cands[ci])
				continue;
			std::string path = normalize_font_path(wide_to_utf8(dataBuf));
			// Prefer .ttf/.otf (TrueType outlines) over .fon/.fnt.
			std::string ext = to_lower(path.substr(path.find_last_of('.') == std::string::npos
								  ? 0
								  : path.find_last_of('.')));
			if (ext == ".ttf" || ext == ".otf" || ext == ".ttc") {
				// confirm the file exists
				FILE *f = fopen(path.c_str(), "rb");
				if (f) {
					fclose(f);
					found = path;
				}
			}
		}
	}
	RegCloseKey(hk);
	return found;
}
