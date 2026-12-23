#pragma once
#include "ae/core/select.hpp"

namespace ae {
// Decode a generation already checked by the publisher. No filenames opened here.
CatalogSnapshot decodeCatalog(const std::string& bytes);
}
