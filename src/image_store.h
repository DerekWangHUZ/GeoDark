#pragma once

#include "settings.h"

#include <string>

namespace geodark {

bool validate_background_image(const std::wstring& path, std::wstring* normalized_extension,
                               std::wstring& error);
bool import_background_image(const std::wstring& source, std::wstring& managed_path,
                             std::wstring& error);
void prune_background_store(const Config& config);

} // namespace geodark
