// Comes first in every file of the second player's copy of the game (see
// SecondGame.h): what both copies share, included outside the copy's
// namespace. The copy's own files then find these headers already included,
// and the names in them outside their namespace.
//
// A header that is missing here fails to compile inside the namespace (the
// standard ones) or gives the copy a class of its own (the engine's).
#pragma once

#include <algorithm>
#include <assert.h>
#include <atomic>
#include <chrono>
#include <ctype.h>
#include <deque>
#include <limits.h>
#include <map>
#include <math.h>
#include <memory>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <time.h>
#include <unordered_map>
#include <utility>
#include <vector>
#include <wchar.h>

#include "engine/Audio.h"
#include "engine/AudioEffects.h"
#include "engine/Bounds.h"
#include "engine/D3DGraphics.h"
#include "engine/Engine.h"
#include "engine/FilePackage.h"
#include "engine/GPUState.h"
#include "engine/GameInterface.h"
#include "engine/GameLocalizedText.h"
#include "engine/Graphics.h"
#include "engine/Input.h"
#include "engine/Joystick.h"
#include "engine/KeyCombo.h"
#include "engine/Keyboard.h"
#include "engine/Loader.h"
#include "engine/Log.h"
#include "engine/Matrix.h"
#include "engine/Mouse.h"
#include "engine/OverridePackages.h"
#include "engine/PropertiesFile.h"
#include "engine/Registry.h"
#include "engine/ResourcePool.h"
#include "engine/Texture.h"
#include "engine/TexturePackage.h"
#include "engine/VertexBuffer.h"
#include "engine/Window.h"
#include "engine/Win32/File.h"
#include "engine/Win32/UserProfile.h"
#include "platform/PlatformDisplay.h"
#include "platform/PlatformFile.h"
#include "platform/PlatformHttp.h"
#include "platform/PlatformInput.h"
#include "platform/PlatformServices.h"
#include "platform/PlatformGraphics.h"
#include "platform/PlatformThread.h"
#include "platform/PlatformTime.h"
#include "platform/PlatformWindow.h"
#include "second/RaceLink.h"
#include "second/SecondGame.h"
