#pragma once

// Shared X11 / IPC constants for GamePlay-Tesla (independent of AllPlay).
#define GPT_APP_NAME          "GamePlay"
#define GPT_VIEW_WINDOW_NAME  "GamePlayView"
#define GPT_TOUCH_ATOM        "_GAMEPLAY_TOUCH_V1"
#define GPT_MODE_ATOM         "_GAMEPLAY_MODE_V1"
#define GPT_STATE_ATOM        "_GAMEPLAY_STATE_V1"
#define GPT_CONTROL_SOCK      "/tmp/gameplay-tesla.sock"

// Side panel and parked-only immersive 16:10 viewport.
#define GPT_SIDE_WIDTH        1180
#define GPT_SIDE_HEIGHT       1020
#define GPT_TOOLBAR_HEIGHT    48
#define GPT_TOP_BAR_HEIGHT    0
#define GPT_BOTTOM_BAR_HEIGHT 0
#define GPT_FULL_WIDTH        1920
#define GPT_FULL_PANEL_HEIGHT (1200 - GPT_TOP_BAR_HEIGHT - GPT_BOTTOM_BAR_HEIGHT)
#define GPT_FULL_HEIGHT       1200
#define GPT_FULL_16X9_HEIGHT  1080

// Touch ClientMessage phase bits
#define GPT_TOUCH_DOWN        1
#define GPT_TOUCH_MOVE        2
#define GPT_TOUCH_UP          3
#define GPT_TOUCH_CANCEL      4
#define GPT_TOUCH_SECOND_SLOT 0x100
