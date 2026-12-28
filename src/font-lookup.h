#pragma once
// Resolves a font file path on Windows for a font face name (e.g. "Segoe UI")
// via the Windows Fonts registry. Returns an existing file path or "".
#include <string>

std::string resolve_font_file(const std::string &face, bool bold, bool italic);
