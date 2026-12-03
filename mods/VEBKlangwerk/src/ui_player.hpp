#pragma once

#include "grml_api.h"

namespace veb_klangwerk {

void registerPlayerUi(const GrmlHostApi* host);
void GRML_CALL renderPlayerTab(const GrmlUiApi* ui, void* userData);

} // namespace veb_klangwerk
