#pragma once
// UnoPython as UnoOS's Python. Include UnoPython's UnoVM sources when building.
#include "PythonRuntime.h"
#include "UnoVM.h"

namespace uno {using UnoPythonRuntime=PythonRuntime<UnoVM>;}
