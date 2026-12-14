// br_bridge.h — мост Black Russia -> движок reVC/prime-engine.
//
// Позволяет загрузить одну модель .mod прямо как RpClump (минуя пустой .img).
// Это первый видимый результат: модель на экране.
#pragma once

#include "rwcore.h"
#include "rpworld.h"

namespace br {

// Загружает <name>.mod из BPC-каталога, расшифровывает TEA, нормализует
// RW-чанки и читает через librw. Возвращает nullptr при ошибке.
RpClump *LoadModAsClump(const char *name);

// Отладочная загрузка в CGame::InitialiseOnceAfterRW (лежит за #ifdef BR_DEBUG_LOAD).
void DebugLoadFirstModel();

} // namespace br
