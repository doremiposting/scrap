#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include "scrapgl.h"
#include <stdio.h>
#include <string.h>
#include <float.h>
#include <math.h>

#include "main.h"
#include "gfxgl.h"
#include "sfxal.h"
#include "scrapgame.h"
#include "gpplayer.h"

#define WINCLASS "scrap"
#define WWIDTH 800
#define WHEIGHT 600
#define PHYSHZ 120.0
#define PHYSMAXSTEP 8
#define KEYWASDOWN 0x40000000

const Gameapi *game;
double nowfps;
int perfstat;

static int glready;
static GLuint mstate;
static int mx, my, syncyaw;

typedef BOOL (WINAPI *Swapintervalfn)(int);
static Swapintervalfn wglswapinterval;
static int vsyncon;

static Scrapkey
vktosk(WPARAM vk) {
  switch (vk) {
    case 'W':       return SK_W;
    case 'A':       return SK_A;
    case 'S':       return SK_S;
    case 'D':       return SK_D;
    case 'E':       return SK_E;
    case 'X':       return SK_X;
    case VK_TAB:    return SK_TAB;
    case VK_UP:     return SK_UP;
    case VK_DOWN:   return SK_DOWN;
    case VK_SPACE:  return SK_SPACE;
    case VK_F1:     return SK_F1;
    case VK_F3:     return SK_F3;
    case VK_F5:     return SK_F5;
    case VK_F9:     return SK_F9;
    case VK_F12:    return SK_F12;
    default:        return SK_NONE;
  }
}

static void
loadswapinterval() {
  PROC p;
  INT_PTR v;
  p = wglGetProcAddress("wglSwapIntervalEXT");
  /* some drivers return junk values instead of NULL for missing functions */
  v = (INT_PTR)p;
  if (v >= -1 && v <= 3) { wglswapinterval = NULL; return; }
  wglswapinterval = (Swapintervalfn)(void (*)(void))p;
}

static void
applyframecap() {
  int want;
  want = (framecap == FRAMECAP_VSYNC);
  vsyncon = 0;
  if (wglswapinterval && wglswapinterval(want ? 1 : 0)) { vsyncon = want; }
  if (want && !vsyncon) {
    fprintf(stderr, "applyframecap: vsync unavailable, using sleep limiter\n");
  }
  fprintf(stderr, "\nframecap: %s\n", framecapname(framecap));
}

static void
limitframe(LARGE_INTEGER freq, LARGE_INTEGER *deadline) {
  LARGE_INTEGER now;
  long long remain;
  DWORD ms;
  deadline->QuadPart += (long long)((double)freq.QuadPart / DEFAULTHZ);
  QueryPerformanceCounter(&now);
  if (now.QuadPart >= deadline->QuadPart) { *deadline = now; return; }
  remain = deadline->QuadPart - now.QuadPart;
  ms = (DWORD)(remain * 1000 / freq.QuadPart);
  if (ms > 1) { Sleep(ms - 1); } /* Sleep will oversleep, leave 1ms to spin */
  do { QueryPerformanceCounter(&now); }
      while (now.QuadPart < deadline->QuadPart);
}


static void
mousedrag(int nx, int ny) {
  int omx, omy;
  omx = mx; omy = my;
  mx = nx; my = ny;
  if (P->view->cm == CAMERA_FREECAM) {
    update((int)mstate, omx, mx, omy, my);
  } else if (P->view->cm == CAMERA_FOLLOW) {
    if (mstate & ROTATE) {
      if (!syncyaw) {
        P->yaw = (float)M_PI - P->view->yaw;
        syncyaw = 1;
      }
      P->view->yaw += (float)(mx - omx) * 0.01f;
      P->yaw -= (float)(mx - omx) * 0.01f;
      P->view->pitch += (float)(my - omy) * 0.005f;
    }
    if (mstate & PAN) {
      P->view->yaw += (float)(mx - omx) * 0.01f;
      P->view->pitch += (float)(my - omy) * 0.005f;
      syncyaw = 0;
    }
  }
  if (P->yaw > M_PI*2) { P->yaw -= (float)(M_PI*2); }
  if (P->yaw < -M_PI*2) { P->yaw += (float)(M_PI*2); }
  if (P->view->yaw > M_PI*2) { P->view->yaw -= (float)(M_PI*2); }
  if (P->view->yaw < -M_PI*2) { P->view->yaw += (float)(M_PI*2); }
}

static LRESULT CALLBACK
windowproc(HWND hwnd, UINT umsg, WPARAM wparam, LPARAM lparam) {
  PAINTSTRUCT ps;
  Scrapkey k;
  switch (umsg) {
    case WM_KEYDOWN:
      if (lparam & KEYWASDOWN) { return 0; } /* ignore autorepeat */
      switch (wparam) {
        case VK_ESCAPE:
        case 'Q':
          PostQuitMessage(0);
          return 0;
        case 'I': wiremesh = !wiremesh; return 0;
        case 'P': animate = !animate; return 0;
        case 'V': showcoll = !showcoll; return 0;
        case 'L': cyclelighting(); return 0;
        case 'F':
          framecap = (Framecap)((framecap + 1) % FRAMECAP_END);
          applyframecap();
          return 0;
        case 'C':
          if (P->view->cm == CAMERA_FOLLOW) { P->view->cm = CAMERA_FREECAM; }
          else if (P->view->cm == CAMERA_FREECAM) {
            P->view->cm = CAMERA_FOLLOW;
            syncyaw = 0;
          }
          return 0;
        default:
          k = vktosk(wparam);
          if (inputset(k, 1) && game->keydown) { game->keydown(k); }
          return 0;
      }
    case WM_KEYUP:
      k = vktosk(wparam);
      if (inputset(k, 0) && game->keyup) { game->keyup(k); }
      return 0;
    case WM_KILLFOCUS:
      inputclear();
      mstate = 0;
      ReleaseCapture();
      return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
      SetCapture(hwnd);
      mx = GET_X_LPARAM(lparam);
      my = GET_Y_LPARAM(lparam);
      mstate |= (umsg == WM_LBUTTONDOWN) ? PAN : ROTATE;
      return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
      mstate &= (GLuint)~((umsg == WM_LBUTTONUP) ? PAN : ROTATE);
      if (!mstate) { ReleaseCapture(); }
      return 0;
    case WM_MOUSEMOVE:
      if (mstate) { mousedrag(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)); }
      return 0;
    case WM_SIZE:
      if (glready) { glreshape(LOWORD(lparam), HIWORD(lparam)); }
      return 0;
    case WM_PAINT:
      BeginPaint(hwnd, &ps);
      EndPaint(hwnd, &ps);
      return 0;
    case WM_CLOSE:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcA(hwnd, umsg, wparam, lparam);
}

static HWND
createwin(HINSTANCE hinst, const char *title, int w, int h) {
  WNDCLASSA wc;
  RECT r;
  DWORD style;
  HWND hwnd;
  memset(&wc, 0, sizeof(wc));
  wc.style = CS_OWNDC;
  wc.lpfnWndProc = windowproc;
  wc.hInstance = hinst;
  wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.lpszClassName = WINCLASS;
  if (!RegisterClassA(&wc)) {
    MessageBoxA(NULL, "createwin: RegisterClass failed", "scrap", MB_OK);
    return NULL;
  }
  style = WS_OVERLAPPEDWINDOW | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
  r.left = 0; r.top = 0; r.right = w; r.bottom = h;
  AdjustWindowRect(&r, style, FALSE);
  hwnd = CreateWindowA(WINCLASS, title, style, CW_USEDEFAULT, CW_USEDEFAULT,
      r.right - r.left, r.bottom - r.top, NULL, NULL, hinst, NULL);
  if (!hwnd) {
    MessageBoxA(NULL, "createwin: CreateWindow failed", "scrap", MB_OK);
  }
  return hwnd;
}

static int
setpixfmt(HDC hdc) {
  PIXELFORMATDESCRIPTOR pfd;
  int pf;
  memset(&pfd, 0, sizeof(pfd));
  pfd.nSize = sizeof(pfd);
  pfd.nVersion = 1;
  pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
  pfd.iPixelType = PFD_TYPE_RGBA;
  pfd.cColorBits = 24;
  pfd.cDepthBits = 24;
  pfd.iLayerType = PFD_MAIN_PLANE;
  pf = ChoosePixelFormat(hdc, &pfd);
  if (pf == 0 || !SetPixelFormat(hdc, pf, &pfd)) {
    MessageBoxA(NULL, "setpixfmt: No suitable pixel format found",
        "scrap", MB_OK);
    return 0;
  }
  return 1;
}
int WINAPI
WinMain(HINSTANCE hinst, HINSTANCE hprev, LPSTR cmdline, int ncmdshow) {
  HWND hwnd;
  HDC hdc;
  HGLRC hrc;
  MSG msg;
  RECT r;
  LARGE_INTEGER freq, then, now, thenr, nowr;
  LARGE_INTEGER deadline;
  double dt, physat, bestfps, worstfps, statacc;
  long long nowft;
  int audiook, quit;
  const double physdt = 1.0 / PHYSHZ;
  UNUSED(hprev); UNUSED(cmdline);

  game = gameapi();
  hwnd = createwin(hinst, game->title, WWIDTH, WHEIGHT);
  if (!hwnd) { return 1; }
  hdc = GetDC(hwnd);
  if (!setpixfmt(hdc)) { return 1; }
  hrc = wglCreateContext(hdc);
  if (!hrc || !wglMakeCurrent(hdc, hrc)) {
    MessageBoxA(NULL, "WinMain: Couldn't create GL context", "scrap", MB_OK);
    return 1;
  }
  fprintf(stderr, "GL RENDERER: %s\nGL version: %s\n",
      glGetString(GL_RENDERER), glGetString(GL_VERSION));
  loadswapinterval();
  applyframecap();
  timeBeginPeriod(1);
  animate = 1;
  wiremesh = 1;
  showcoll = 0;
  lightmode = LIGHT_DAY;
  perfstat = 1;
  glinit();
  glready = 1;
  audiook = alinit();
  if (audiook) {
    if (!almusicload("assets/bg_s.ogg")) {
      fprintf(stderr, "WinMain: OpenAL laoded but failed to load bgm\n");
    }
  } else {
    fprintf(stderr, "WinMain: alinit failed, ontinuing without audio\n");
  }
  if (game->init(audiook) < 0) {
    fprintf(stderr, "WinMain: game data loaded with errors");
  }
  GetClientRect(hwnd, &r);
  glreshape(r.right, r.bottom);
  ShowWindow(hwnd, ncmdshow);

  QueryPerformanceFrequency(&freq);
  QueryPerformanceCounter(&then);
  deadline = then;
  physat = 0.0;
  statacc = 0.0f;
  bestfps = 0.0f; worstfps = DBL_MAX; nowfps = 0.0;
  msg.wParam = 0;
  quit = 0;
  while (!quit) {
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) { quit = 1; break; }
      TranslateMessage(&msg);
      DispatchMessageA(&msg);
    }
    if (quit) { break; }
    QueryPerformanceCounter(&now);
    dt = (double)(now.QuadPart - then.QuadPart) / (double)freq.QuadPart;
    then = now;
    physat += dt;
    if (physat > physdt * PHYSMAXSTEP) { physat = physdt * PHYSMAXSTEP; }
    while (physat >= physdt) {
      if (game->fixedstep) { game->fixedstep((float)physdt); }
      physat -= physdt;
    }
    if (game->frame) { game->frame(dt); }
    alsetlistener(P->view->x, P->view->y, P->view->z,
        P->view->yaw, P->view->pitch);
    if (perfstat) { QueryPerformanceCounter(&thenr); }
    render();
    SwapBuffers(hdc);
    if (perfstat) {
      QueryPerformanceCounter(&nowr);
      nowft = (long long)((nowr.QuadPart - thenr.QuadPart) * 1000000000LL
          / freq.QuadPart);
      nowfps = dt > 0.0 ? 1.0 / dt : 0.0f;
      if (bestfps < nowfps) { bestfps = nowfps; }
      if (worstfps > nowfps) { worstfps = nowfps; }
      statacc += dt;
      if (statacc >= 0.25) {
        statacc = 0.0;
        fprintf(stderr, "\rFR: %.2f FPS (best %.2f, worst %.2f), FT: %lld ns",
            nowfps, bestfps, worstfps, nowft);
      }
    }
    if (framecap == FRAMECAP_SLEEP ||
        (framecap == FRAMECAP_VSYNC && !vsyncon)) {
      limitframe(freq, &deadline);
    } else {
      QueryPerformanceCounter(&deadline);
    }
  }
  game->kill();
  timeEndPeriod(1);
  glready = 0;
  glkill();
  alkill();
  wglMakeCurrent(NULL, NULL);
  wglDeleteContext(hrc);
  ReleaseDC(hwnd, hdc);
  DestroyWindow(hwnd);
  fprintf(stderr, "\rDone.                                                        \n");
  fprintf(stderr, "Framerates: best: %.2f, worst %.2f\n", bestfps, worstfps);
  return (int)msg.wParam;
}
