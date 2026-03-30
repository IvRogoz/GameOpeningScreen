#define WIN32_LEAN_AND_MEAN
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <windows.h>

#define WINDOW_CLASS_NAME "DissolveScreenWindow"
#define TIMER_ID 1
#define FRAME_MS 16
#define TILE_SIZE 24
#define DISSOLVE_MS 7000
#define TEXT_FADE_MS 1800

typedef struct Tile {
  uint16_t start_ms;
  uint16_t duration_ms;
  int8_t jitter_x;
  int8_t jitter_y;
} Tile;

typedef struct AppState {
  HBITMAP screenshot_bmp;
  HBITMAP old_screenshot_bmp;
  HDC screenshot_dc;
  HDC backbuffer_dc;
  HBITMAP backbuffer_bmp;
  HBITMAP old_backbuffer_bmp;
  HFONT message_font;
  Tile *tiles;
  DWORD start_tick;
  int screen_x;
  int screen_y;
  int screen_w;
  int screen_h;
  int cols;
  int rows;
} AppState;

static int clamp_int(int value, int min_value, int max_value) {
  if (value < min_value) {
    return min_value;
  }
  if (value > max_value) {
    return max_value;
  }
  return value;
}

static int random_range(int min_value, int max_value) {
  return min_value + (rand() % (max_value - min_value + 1));
}

static void cleanup_app_state(AppState *app) {
  if (!app) {
    return;
  }

  if (app->message_font) {
    DeleteObject(app->message_font);
    app->message_font = NULL;
  }

  if (app->backbuffer_dc) {
    if (app->old_backbuffer_bmp) {
      SelectObject(app->backbuffer_dc, app->old_backbuffer_bmp);
      app->old_backbuffer_bmp = NULL;
    }
    if (app->backbuffer_bmp) {
      DeleteObject(app->backbuffer_bmp);
      app->backbuffer_bmp = NULL;
    }
    DeleteDC(app->backbuffer_dc);
    app->backbuffer_dc = NULL;
  }

  if (app->screenshot_dc) {
    if (app->old_screenshot_bmp) {
      SelectObject(app->screenshot_dc, app->old_screenshot_bmp);
      app->old_screenshot_bmp = NULL;
    }
    if (app->screenshot_bmp) {
      DeleteObject(app->screenshot_bmp);
      app->screenshot_bmp = NULL;
    }
    DeleteDC(app->screenshot_dc);
    app->screenshot_dc = NULL;
  }

  free(app->tiles);
  app->tiles = NULL;
}

static BOOL create_font_for_screen(AppState *app) {
  int font_height = app->screen_h / 9;
  font_height = clamp_int(font_height, 40, 140);

  app->message_font =
      CreateFontA(-font_height, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, VARIABLE_PITCH, "Segoe UI");

  return app->message_font != NULL;
}

static BOOL capture_screen_bitmap(AppState *app) {
  HDC screen_dc = NULL;

  app->screen_x = GetSystemMetrics(SM_XVIRTUALSCREEN);
  app->screen_y = GetSystemMetrics(SM_YVIRTUALSCREEN);
  app->screen_w = GetSystemMetrics(SM_CXVIRTUALSCREEN);
  app->screen_h = GetSystemMetrics(SM_CYVIRTUALSCREEN);

  screen_dc = GetDC(NULL);
  if (!screen_dc) {
    return FALSE;
  }

  app->screenshot_dc = CreateCompatibleDC(screen_dc);
  app->backbuffer_dc = CreateCompatibleDC(screen_dc);
  if (!app->screenshot_dc || !app->backbuffer_dc) {
    ReleaseDC(NULL, screen_dc);
    return FALSE;
  }

  app->screenshot_bmp =
      CreateCompatibleBitmap(screen_dc, app->screen_w, app->screen_h);
  app->backbuffer_bmp =
      CreateCompatibleBitmap(screen_dc, app->screen_w, app->screen_h);
  if (!app->screenshot_bmp || !app->backbuffer_bmp) {
    ReleaseDC(NULL, screen_dc);
    return FALSE;
  }

  app->old_screenshot_bmp =
      (HBITMAP)SelectObject(app->screenshot_dc, app->screenshot_bmp);
  app->old_backbuffer_bmp =
      (HBITMAP)SelectObject(app->backbuffer_dc, app->backbuffer_bmp);

  BitBlt(app->screenshot_dc, 0, 0, app->screen_w, app->screen_h, screen_dc, app->screen_x, app->screen_y, SRCCOPY);

  ReleaseDC(NULL, screen_dc);
  return TRUE;
}

static BOOL init_tiles(AppState *app) {
  int count = 0;
  int i = 0;

  app->cols = (app->screen_w + TILE_SIZE - 1) / TILE_SIZE;
  app->rows = (app->screen_h + TILE_SIZE - 1) / TILE_SIZE;
  count = app->cols * app->rows;

  app->tiles = (Tile *)calloc((size_t)count, sizeof(Tile));
  if (!app->tiles) {
    return FALSE;
  }

  for (i = 0; i < count; ++i) {
    app->tiles[i].start_ms = (uint16_t)random_range(0, DISSOLVE_MS - 1400);
    app->tiles[i].duration_ms = (uint16_t)random_range(400, 1400);
    app->tiles[i].jitter_x = (int8_t)random_range(-10, 10);
    app->tiles[i].jitter_y = (int8_t)random_range(-10, 10);
  }

  return TRUE;
}

static BOOL initialize_app(HWND hwnd, AppState *app) {
  ZeroMemory(app, sizeof(*app));

  srand((unsigned int)(time(NULL) ^ GetTickCount()));

  if (!capture_screen_bitmap(app)) {
    cleanup_app_state(app);
    return FALSE;
  }

  if (!init_tiles(app)) {
    cleanup_app_state(app);
    return FALSE;
  }

  if (!create_font_for_screen(app)) {
    cleanup_app_state(app);
    return FALSE;
  }

  app->start_tick = GetTickCount();
  SetWindowPos(hwnd, HWND_TOPMOST, app->screen_x, app->screen_y, app->screen_w, app->screen_h, SWP_SHOWWINDOW);

  return TRUE;
}

static void draw_welcome_text(AppState *app, DWORD elapsed_ms) {
  const char *message = "WELCOME";
  RECT rc;
  int text_phase = (int)elapsed_ms - (DISSOLVE_MS - 1200);
  int intensity = clamp_int((text_phase * 255) / TEXT_FADE_MS, 0, 255);
  COLORREF glow = RGB(intensity, intensity, intensity);
  COLORREF shadow = RGB(intensity / 3, intensity / 3, intensity / 3);

  if (intensity <= 0) {
    return;
  }

  SelectObject(app->backbuffer_dc, app->message_font);
  SetBkMode(app->backbuffer_dc, TRANSPARENT);

  rc.left = 0;
  rc.top = 0;
  rc.right = app->screen_w;
  rc.bottom = app->screen_h;

  OffsetRect(&rc, 3, 3);
  SetTextColor(app->backbuffer_dc, shadow);
  DrawTextA(app->backbuffer_dc, message, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  OffsetRect(&rc, -3, -3);
  SetTextColor(app->backbuffer_dc, glow);
  DrawTextA(app->backbuffer_dc, message, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void render_frame(AppState *app, HDC target_dc) {
  DWORD elapsed_ms = GetTickCount() - app->start_tick;
  int row = 0;
  int col = 0;
  int tile_index = 0;

  RECT fill_rect;
  fill_rect.left = 0;
  fill_rect.top = 0;
  fill_rect.right = app->screen_w;
  fill_rect.bottom = app->screen_h;

  FillRect(app->backbuffer_dc, &fill_rect, (HBRUSH)GetStockObject(BLACK_BRUSH));

  for (row = 0; row < app->rows; ++row) {
    for (col = 0; col < app->cols; ++col, ++tile_index) {
      Tile *tile = &app->tiles[tile_index];
      int src_x = col * TILE_SIZE;
      int src_y = row * TILE_SIZE;
      int tile_w = TILE_SIZE;
      int tile_h = TILE_SIZE;
      int local_ms;
      double progress;
      int draw_w;
      int draw_h;
      int dest_x;
      int dest_y;

      if (src_x + tile_w > app->screen_w) {
        tile_w = app->screen_w - src_x;
      }
      if (src_y + tile_h > app->screen_h) {
        tile_h = app->screen_h - src_y;
      }

      if ((int)elapsed_ms <= tile->start_ms) {
        BitBlt(app->backbuffer_dc, src_x, src_y, tile_w, tile_h, app->screenshot_dc, src_x, src_y, SRCCOPY);
        continue;
      }

      local_ms = (int)elapsed_ms - tile->start_ms;
      if (local_ms >= tile->duration_ms) {
        continue;
      }

      progress = (double)local_ms / (double)tile->duration_ms;
      draw_w = (int)(tile_w * (1.0 - progress * 0.82));
      draw_h = (int)(tile_h * (1.0 - progress * 0.82));

      if (draw_w < 1 || draw_h < 1) {
        continue;
      }

      dest_x = src_x + (tile_w - draw_w) / 2 +  (int)(tile->jitter_x * progress * 1.5);
      dest_y = src_y + (tile_h - draw_h) / 2 +  (int)(tile->jitter_y * progress * 1.5) + (int)(progress * progress * 14.0);

      StretchBlt(app->backbuffer_dc, dest_x, dest_y, draw_w, draw_h, app->screenshot_dc, src_x, src_y, tile_w, tile_h, SRCCOPY);
    }
  }

  draw_welcome_text(app, elapsed_ms);

  BitBlt(target_dc, 0, 0, app->screen_w, app->screen_h, app->backbuffer_dc, 0, 0, SRCCOPY);
}

static LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM w_param, LPARAM l_param) {
  AppState *app = (AppState *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);

  switch (msg) {
  case WM_CREATE: {
    CREATESTRUCTA *create = (CREATESTRUCTA *)l_param;
    app = (AppState *)create->lpCreateParams;
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)app);
    if (!initialize_app(hwnd, app)) {
      return -1;
    }
    SetTimer(hwnd, TIMER_ID, FRAME_MS, NULL);
    return 0;
  }

  case WM_TIMER:
    if (w_param == TIMER_ID) {
      InvalidateRect(hwnd, NULL, FALSE);
    }
    return 0;

  case WM_KEYDOWN:
    if (w_param == VK_ESCAPE) {
      DestroyWindow(hwnd);
      return 0;
    }
    return 0;

  case WM_ERASEBKGND:
    return 1;

  case WM_PAINT:
    if (app) {
      PAINTSTRUCT ps;
      HDC paint_dc = BeginPaint(hwnd, &ps);
      render_frame(app, paint_dc);
      EndPaint(hwnd, &ps);
      return 0;
    }
    break;

  case WM_DESTROY:
    KillTimer(hwnd, TIMER_ID);
    if (app) {
      cleanup_app_state(app);
    }
    PostQuitMessage(0);
    return 0;
  }

  return DefWindowProcA(hwnd, msg, w_param, l_param);
}

int APIENTRY WinMain(HINSTANCE instance, HINSTANCE prev_instance, LPSTR cmd_line, int show_cmd) {
  WNDCLASSA wc;
  HWND hwnd;
  MSG msg;
  AppState app;

  (void)prev_instance;
  (void)cmd_line;
  (void)show_cmd;

  ZeroMemory(&wc, sizeof(wc));
  wc.lpfnWndProc = window_proc;
  wc.hInstance = instance;
  wc.lpszClassName = WINDOW_CLASS_NAME;
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);

  if (!RegisterClassA(&wc)) {
    return 1;
  }

  hwnd = CreateWindowExA(WS_EX_TOPMOST, WINDOW_CLASS_NAME, "Dissolve Screen", WS_POPUP, 0, 0, 0, 0, NULL, NULL, instance, &app);

  if (!hwnd) {
    return 1;
  }

  ShowWindow(hwnd, SW_SHOW);
  UpdateWindow(hwnd);

  while (GetMessageA(&msg, NULL, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageA(&msg);
  }

  return (int)msg.wParam;
}
