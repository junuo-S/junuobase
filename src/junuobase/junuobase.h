#pragma once

// junuobase convenience umbrella. Pulls in every layer, therefore requires Qt.
// QtCore-only consumers include "junuobase/qt.h"; Qt-free consumers (for
// example the injected wechathook module) include "junuobase/core.h".
#include "core.h"
#include "qt.h"
#include "qt_gui.h"