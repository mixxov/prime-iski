#pragma once

#include "rwcore.h"

namespace br {

// Must be called on the RenderWare thread with the GLES context current.
RwTexture *LoadBtxAsTexture(const char *name);
void InstallTextureReader();
void RestoreTextureReader();
void DebugLoadFirstTexture();

} // namespace br
