#pragma once

#define IDR_ISLAND 101

#ifndef RC_INVOKED
#define NOMINMAX
#include <windows.h>
#include "GameReader.h"

constexpr UINT WM_MAP_STATE = WM_APP + 1;
void UpdateMap(MapState state);
LRESULT CALLBACK MapWindow(HWND window, UINT msg, WPARAM wp, LPARAM lp);
#endif
