// A hidden X window OCCT can bind Qt's GL context to. Kept in its own file so
// the X11 macros (None, Bool, Status...) stay away from Qt and OCCT headers.
#include <GL/glx.h>
#include <X11/Xlib.h>

namespace tsr::app {

// OCCT renders into Qt's FBO, but it still glXMakeCurrent()s its context on an
// X window and reads that window's visual. Neither the widget's window nor the
// top-level one is guaranteed to match the config Qt created the context
// with (the NVIDIA driver crashes or refuses), and Qt's offscreen surface may
// be a pbuffer, which OCCT rejects. So make an unmapped 1x1 window from the
// context's own fbconfig. Needs the context current. Returns 0 on failure.
unsigned long glxWindowForCurrentContext() {
  Display* dpy = glXGetCurrentDisplay();
  GLXContext ctx = glXGetCurrentContext();
  if (!dpy || !ctx) return 0;
  static Display* cachedDpy = nullptr;
  static GLXContext cachedCtx = nullptr;
  static Window cached = 0;
  if (cached && dpy == cachedDpy && ctx == cachedCtx) return cached;

  int id = 0;
  if (glXQueryContext(dpy, ctx, GLX_FBCONFIG_ID, &id) != Success) return 0;
  int screen = DefaultScreen(dpy);
  glXQueryContext(dpy, ctx, GLX_SCREEN, &screen);
  const int attrs[] = {GLX_FBCONFIG_ID, id, 0};
  int n = 0;
  GLXFBConfig* cfgs = glXChooseFBConfig(dpy, screen, attrs, &n);
  if (!cfgs || n < 1) return 0;
  XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, cfgs[0]);
  XFree(cfgs);
  if (!vi) return 0;
  const Window root = RootWindow(dpy, vi->screen);
  XSetWindowAttributes wa{};
  wa.colormap = XCreateColormap(dpy, root, vi->visual, AllocNone);
  wa.border_pixel = 0;
  const Window w = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, vi->depth, InputOutput, vi->visual,
                                 CWColormap | CWBorderPixel, &wa);
  XFree(vi);
  XSync(dpy, False);
  cachedDpy = dpy;
  cachedCtx = ctx;
  cached = w;
  return w;
}

}  // namespace tsr::app
