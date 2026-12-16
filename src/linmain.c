#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>

#include <time.h>
#include <errno.h>

#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#include <GL/glx.h>
#include <GL/glext.h>

#include "main.h"
#include "gfxgl.h"
#include "sfxal.h"
#include "scrapgame.h"
#include "gpplayer.h"

#define GETNS(ts) (clock_gettime(CLOCK_MONOTONIC, &ts))
#define DIFFNS(start, end) \
      ((int64_t)((end).tv_sec - (start).tv_sec) * 1000000000LL + \
      ((end).tv_nsec - (start).tv_nsec))

int screen;
XWindowAttributes wa = {0};
XSetWindowAttributes swa = {0};
XVisualInfo *vi;
Atom wmdelwin;
GC gc;
GLXContext glc;
Colormap cmap;
Display *display;
Window window;
struct timespec thene, thenr, nowe, nowr, frmst, frmend;
int WWIDTH, WHEIGHT;
struct timespec tthen, tnow;
double nowfps;
long long dtns, physat;
int perfstat;
static int audiook;

typedef void (*Glxswapextfn)(Display *, GLXDrawable, int);
typedef int (*Glxswapmesafn)(unsigned int);
static Glxswapextfn glxswapext;
static Glxswapmesafn glxswapmesa;
static int vsyncon;

const Gameapi *game;

static Scrapkey
xkeytosk(KeySym ks) {
  switch (ks) {
    case 'w':       return SK_W;
    case 'a':       return SK_A;
    case 's':       return SK_S;
    case 'd':       return SK_D;
    case 'e':       return SK_E;
    case 'x':       return SK_X;
    case XK_Tab:    return SK_TAB;
    case XK_Up:     return SK_UP;
    case XK_Down:   return SK_DOWN;
    case XK_space:  return SK_SPACE;
    case XK_F1:     return SK_F1;
    case XK_F3:     return SK_F3;
    case XK_F5:     return SK_F5;
    case XK_F9:     return SK_F9;
    case XK_F12:    return SK_F12;
    default:        return SK_NONE;
  }
}

static int visattribs[] = {
  GLX_RGBA,
  GLX_DOUBLEBUFFER,
  GLX_DEPTH_SIZE, 24,
  GLX_RED_SIZE, 8,
  GLX_GREEN_SIZE, 8,
  GLX_BLUE_SIZE, 8,
  None
};

static int
hasglxext(const char *name) {
  const char *s, *p;
  size_t n;
  s = glXQueryExtensionsString(display, screen);
  if (!s) { return 0; }
  n = strlen(name);
  for (p = s; (p = strstr(p, name)) != NULL; p += n) {
    if ((p == s || p[-1] == ' ') && (p[n] == ' ' || p[n] == '\0')) { return 1; }
  }
  return 0;
}

static void
loadswapinterval() {
  if (hasglxext("GLX_EXT_swap_control")) {
    glxswapext = (Glxswapextfn)glXGetProcAddressARB(
        (const GLubyte *)"glXSwapIntervalEXT");
  }
  if (hasglxext("GL_MESA_swap_control")) {
    glxswapmesa = (Glxswapmesafn)glXGetProcAddressARB(
        (const GLubyte *)"glXSwapIntervalMESA");
  }
}

static void
applyframecap() {
  int want;
  want = (framecap == FRAMECAP_VSYNC) ? 1 : 0;
  vsyncon = 0;
  if (glxswapext) {
    glxswapext(display, window, want);
    vsyncon = want;
  } else if (glxswapmesa) {
    if (glxswapmesa((unsigned int)want) == 0) { vsyncon = want; }
  }
  if (want && !vsyncon) {
    fprintf(stderr, "applyframecap: vsync unavailable, using sleep limiter\n");
  }
  fprintf(stderr, "\nframe cap: %s\n", framecapname(framecap));
}

static void
limitframe(struct timespec *deadline) {
  struct timespec now;
  deadline->tv_nsec += (long)(1000000000.0 / DEFAULTHZ);
  while (deadline->tv_nsec >= 1000000000L) {
    deadline->tv_nsec -= 1000000000L;
    deadline->tv_sec++;
  }
  GETNS(now);
  if (DIFFNS(now, *deadline) <= 0) { *deadline = now; return; }
  while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, deadline, NULL) 
      == EINTR) {}
}

void
x11init() {
  WWIDTH = 800;
  WHEIGHT = 600;
  display = XOpenDisplay(NULL);
  if (!display) { fprintf(stderr, "Couldn't open display!\n"); exit(1);}
  XkbSetDetectableAutoRepeat(display, True, NULL);
  screen = DefaultScreen(display);
  vi = glXChooseVisual(display, screen, visattribs);
  if (!vi) { fprintf(stderr, "No suitable GLX visual\n"); exit(1); }
  cmap = XCreateColormap(display, RootWindow(display, vi->screen), vi->visual, AllocNone);
  swa.colormap = cmap;
  swa.border_pixel = 0;
  swa.event_mask  = StructureNotifyMask | ExposureMask | KeyPressMask | KeyReleaseMask |
      ButtonPressMask | ButtonReleaseMask | PointerMotionMask | FocusChangeMask;
  window = XCreateWindow(
    display, RootWindow(display, vi->screen),
    0, 0, (unsigned int)WWIDTH, (unsigned int)WHEIGHT,
    0, vi->depth, InputOutput, vi->visual,
    CWColormap | CWBorderPixel | CWEventMask, &swa
  );
  wmdelwin = XInternAtom(display, "WM_DELETE_WINDOW", False);
  XSetWMProtocols(display, window, &wmdelwin, 1);
  XStoreName(display, window, gameapi()->title);
  XMapWindow(display, window);
  XSync(display, 0);
  glc = glXCreateContext(display, vi, NULL, 1);
  if (!glc) { fprintf(stderr, "Cannot create ogl context!\n"); exit(1); }
  glXMakeCurrent(display, window, glc);
  fprintf(stderr, "GL Renderer: %s\n" "GL version: %s\n",
    glGetString(GL_RENDERER), glGetString(GL_VERSION));
  loadswapinterval();
  applyframecap();
  animate = 1;
  wiremesh = 1;
  showcoll = 0;
  lightmode = LIGHT_DAY;
  perfstat = 1;
  glinit();
  audiook = alinit();
  if (audiook) {
    if (!almusicload("assets/bg_s.ogg")) {
      fprintf(stderr, "x11init: failed to load bgm\n");
    }
  } else {
    fprintf(stderr, "x11init: alinitfailed, continuing without audio\n");
  }
  GETNS(tthen); GETNS(tnow); GETNS(thenr); GETNS(nowr); GETNS(frmst); GETNS(frmend);
  XFree(vi);
}

void
x11kill() {
  glkill();
  alkill();
  glXMakeCurrent(display, None, NULL);
  glXDestroyContext(display, glc);
  XDestroyWindow(display, window);
  XCloseDisplay(display);
}

int
main(int argc, char *argv[]) {
  XEvent ev;
  int doexit;
  double dt;
  long long nowft;
  double bestfps, worstfps;
  double statacc;
  struct timespec deadline;
  GLuint state;
  int omx, mx, omy, my;
  int syncyaw;
  KeySym sym;
  const long long physdt = 1000000000LL / 120;
  const float physdtf = (float)(1.0 / 120.0);
  const long long physmax = physdt * 8;
  Scrapkey k;
  UNUSED(argc); UNUSED(argv);
  scrw = WWIDTH; scrh = WHEIGHT;
  omx = mx = omy = my = 0;
  state = 0;
  doexit = 0;
  physat = 0;
  bestfps = 0.0; worstfps = DBL_MAX; nowft = 0; nowfps = 0.0;
  syncyaw = 0;
  srand((unsigned)time(NULL));
  staticsinit();
  x11init();
  game = gameapi();
  if (game->init(audiook) < 0) {
    fprintf(stderr, "main: game data loaded with errors\n");
  }
  glreshape(WWIDTH, WHEIGHT);
  GETNS(deadline);
  statacc = 0.0;
  while (!doexit) {
    GETNS(frmst);
    while (XPending(display) > 0) {
      XNextEvent(display, &ev);
      switch (ev.type) {
        case ConfigureNotify:
          WWIDTH = ev.xconfigure.width;
          WHEIGHT = ev.xconfigure.height;
          glreshape(ev.xconfigure.width, ev.xconfigure.height);
          break;
        case KeyPress:
          sym = XLookupKeysym(&ev.xkey, 0);
          switch (sym) {
            case 'i':
              wiremesh = !wiremesh;
              break;
            case 'p':
              animate = !animate;
              break;
            case 'v':
              showcoll = !showcoll;
              break;
            case 'l':
              cyclelighting();
              break;
            case 'f':
              framecap = (Framecap)((framecap + 1) % FRAMECAP_END);
              applyframecap();
              break;
            case 'q':
            case XK_Escape:
              doexit = 1;
              break;
            case 'c':
              if (P->view->cm == CAMERA_FOLLOW) {
                P->view->cm = CAMERA_FREECAM;
              } else if (P->view->cm == CAMERA_FREECAM) {
                P->view->cm = CAMERA_FOLLOW;
                syncyaw = 0;
              }
              break;
            default:
              k = xkeytosk(sym);
              if (inputset(k, 1) && game->keydown) { game->keydown(k); }
              break;
          }
          break;
          case KeyRelease:
            k = xkeytosk(XLookupKeysym(&ev.xkey, 0));
            if (inputset(k, 0) && game->keyup) { game->keyup(k);}
            break;
          case FocusOut:
            inputclear();
            break;
          case ButtonPress:
            mx = ev.xbutton.x;
            my = ev.xbutton.y;
            if (ev.xbutton.button == Button1) { state |= PAN; }
            if (ev.xbutton.button == Button3) { state |= ROTATE; }
            XGrabPointer(display, window, True,
              ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
              GrabModeAsync, GrabModeAsync,
              None, None, CurrentTime
            );
            break;
          case ButtonRelease:
            if (ev.xbutton.button == Button1) { state &= (GLuint)(~PAN); }
            if (ev.xbutton.button == Button3) { state &= (GLuint)(~ROTATE); }
            if (!state) { XUngrabPointer(display, CurrentTime); }
            break;
          case MotionNotify:
            omx = mx; omy = my;
            mx = ev.xmotion.x; my = ev.xmotion.y;
            if (P->view->cm == CAMERA_FREECAM) { update((int)state, omx, mx, omy, my); }
            else if (P->view->cm == CAMERA_FOLLOW) {
              if (state & ROTATE) {
                if (!syncyaw) {
                  P->yaw = (float)M_PI - P->view->yaw;
                  syncyaw = 1;
                }
                P->view->yaw += (float)(mx-omx) * 0.01f; 
                P->yaw -= (float)(mx-omx) * 0.01f;
                P->view->pitch += (float)(my-omy) * 0.005f;
              }
              if (state & PAN) {
                P->view->yaw += (float)(mx-omx) * 0.01f; 
                P->view->pitch += (float)(my-omy) * 0.005f;
                syncyaw = 0;
              }
            }
            if (P->yaw > M_PI*2) { P->yaw -= (float)(M_PI*2); }
            if (P->yaw < -M_PI*2) { P->yaw += (float)(M_PI*2); }
            if (P->view->yaw > M_PI*2) { P->view->yaw -= (float)(M_PI*2); }
            if (P->view->yaw < -M_PI*2) { P->view->yaw += (float)(M_PI*2); }
            break;
          case ClientMessage: {
            if ((Atom) ev.xclient.data.l[0] == wmdelwin) { doexit = 1; }
            break;
          default:
            /* if (ev.type == CompletionType) {} */
            break;
          }
        }
      }
    GETNS(frmend); GETNS(tnow);
    dtns = DIFFNS(tthen, tnow);
    physat += dtns;
    if (physat > physmax) { physat = physmax; }
    while (physat >= physdt) {
      if (game->fixedstep) { game->fixedstep(physdtf); }
      physat -= physdt;
    }
    dt = (((double)tnow.tv_sec - (double)tthen.tv_sec) + ((double)tnow.tv_nsec - (double)tthen.tv_nsec)/1000000000.0);
    tthen = tnow;
    if (game->frame) { game->frame(dt); }
    alsetlistener(P->view->x, P->view->y, P->view->z,
        P->view->yaw, P->view->pitch);
    if (perfstat) { GETNS(thenr); }
    render();
    glXSwapBuffers(display, window);
    if (perfstat) {
      GETNS(nowr);
      nowft = DIFFNS(thenr, nowr);
      nowfps = dt > 0.0 ? 1.0 / dt : 0.0;
      if (bestfps < nowfps) { bestfps = nowfps; }
      if (worstfps > nowfps) { worstfps = nowfps; }
      statacc += dt;
      if (statacc >= 0.25) {
        statacc = 0.0;
        fprintf(stderr, "\rFR: %.2f FPS (best: %.2f, worst %.2f), FT: %lld ns", 
            nowfps, bestfps, worstfps, nowft);
      }
    }
    if (framecap == FRAMECAP_SLEEP ||
        (framecap == FRAMECAP_VSYNC && !vsyncon)) {
      limitframe(&deadline);
    } else {
      GETNS(deadline);
    }
  }
  game->kill();
  x11kill();
  fprintf(stderr, "\rDone.                                                        \n");
  fprintf(stderr, "Framerates: best: %.2f, worst: %.2f\n", bestfps, worstfps);
}
