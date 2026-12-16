// bhwall: a tiny native host for the black hole wallpapers. No browser, no WebView2.
// It runs the same GLSL shaders as the HTML files (extracted by gen_data.py) in a plain OpenGL 3.3 window.
// The window is a child of the desktop (Progman) placed behind the icons, so it shows as the wallpaper.
//
//   bhwall.exe [version]            version = ascii | standard | hd | nasa (default nasa), data in .\data\<version>
//                                   (build the data first: python gen_data.py)
//   bhwall.exe version --window     normal 1280x720 window (for testing, does not touch the desktop)
//   bhwall.exe version --shot f.bmp render one frame at 1920x1080 into a bmp and exit (for checking the look)
//   bhwall.exe version --always     never pause (to measure the cost of drawing)
//   bhwall.exe version --bench      time 150 frames back to back, write bench.txt (--benchfull = redraw everything each frame)
//   bhwall.exe version --trace      record real frame spacing for 150 frames, write trace.txt
//   bhwall.exe --stop               ask a running copy to quit (it then does NOT restart itself)
//
// Pausing: it only draws while the desktop (or taskbar) has the focus, like Lively's "Applications focused = Pause".
// A paused host does no GPU work at all and holds only its textures (a few MB).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <dwmapi.h>
#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>

#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shcore.lib")
#pragma comment(lib, "dwmapi.lib")

// ---- OpenGL entry points beyond 1.1, loaded by hand so no extra library is needed ----
#define GL_TEXTURE0 0x84C0
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_COLOR_ATTACHMENT1 0x8CE1
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_RGBA16UI 0x8D76
#define GL_RGBA_INTEGER 0x8D99
#define GL_R8 0x8229
#define GL_RED 0x1903
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_BGRA 0x80E1
typedef char GLchar;
typedef ptrdiff_t GLsizeiptr;
#define GLFN(ret, name, args) typedef ret (APIENTRY *PFN_##name) args; static PFN_##name name;
GLFN(GLuint, glCreateShader, (GLenum))
GLFN(void, glShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*))
GLFN(void, glCompileShader, (GLuint))
GLFN(void, glGetShaderiv, (GLuint, GLenum, GLint*))
GLFN(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))
GLFN(GLuint, glCreateProgram, (void))
GLFN(void, glAttachShader, (GLuint, GLuint))
GLFN(void, glLinkProgram, (GLuint))
GLFN(void, glGetProgramiv, (GLuint, GLenum, GLint*))
GLFN(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*))
GLFN(void, glUseProgram, (GLuint))
GLFN(GLint, glGetUniformLocation, (GLuint, const GLchar*))
GLFN(void, glUniform1i, (GLint, GLint))
GLFN(void, glUniform1f, (GLint, GLfloat))
GLFN(void, glUniform2f, (GLint, GLfloat, GLfloat))
GLFN(void, glUniform3fv, (GLint, GLsizei, const GLfloat*))
GLFN(void, glGenFramebuffers, (GLsizei, GLuint*))
GLFN(void, glDeleteFramebuffers, (GLsizei, const GLuint*))
GLFN(void, glBindFramebuffer, (GLenum, GLuint))
GLFN(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))
GLFN(void, glDrawBuffers, (GLsizei, const GLenum*))
GLFN(GLenum, glCheckFramebufferStatus, (GLenum))
GLFN(void, glActiveTexture, (GLenum))
GLFN(void, glGenVertexArrays, (GLsizei, GLuint*))
GLFN(void, glBindVertexArray, (GLuint))
GLFN(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))
typedef BOOL (WINAPI *PFN_wglSwapIntervalEXT)(int);
typedef HGLRC (WINAPI *PFN_wglCreateContextAttribsARB)(HDC, HGLRC, const int*);

static void loadGL() {
#define L(n) n = (PFN_##n)wglGetProcAddress(#n)
  L(glCreateShader); L(glShaderSource); L(glCompileShader); L(glGetShaderiv); L(glGetShaderInfoLog);
  L(glCreateProgram); L(glAttachShader); L(glLinkProgram); L(glGetProgramiv); L(glGetProgramInfoLog);
  L(glUseProgram); L(glGetUniformLocation); L(glUniform1i); L(glUniform1f); L(glUniform2f); L(glUniform3fv);
  L(glGenFramebuffers); L(glDeleteFramebuffers); L(glBindFramebuffer); L(glFramebufferTexture2D);
  L(glDrawBuffers); L(glCheckFramebufferStatus); L(glActiveTexture); L(glGenVertexArrays); L(glBindVertexArray);
  L(glBlitFramebuffer);
#undef L
}

// ---- small helpers ----
static void fail(const char* msg) { MessageBoxA(nullptr, msg, "bhwall", MB_ICONERROR); ExitProcess(1); }
static std::string readFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary); if (!f) fail(("Cannot open " + p).c_str());
  std::stringstream s; s << f.rdbuf(); return s.str();
}
static std::map<std::string, std::string> cfg;
static double cf(const char* k) { auto i = cfg.find(k); return i == cfg.end() ? 0.0 : atof(i->second.c_str()); }
static void loadCfg(const std::string& dir) {
  std::stringstream s(readFile(dir + "\\cfg.txt")); std::string line;
  while (std::getline(s, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t e = line.find('='); if (e == std::string::npos) continue;
    cfg[line.substr(0, e)] = line.substr(e + 1);   // value kept verbatim (the ASCII ramp starts with a space)
  }
}
static GLuint compile(GLenum type, const std::string& src, const char* what) {
  GLuint s = glCreateShader(type); const char* c = src.c_str();
  glShaderSource(s, 1, &c, nullptr); glCompileShader(s);
  GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[4096]; glGetShaderInfoLog(s, 4096, nullptr, log); std::string m = std::string(what) + ": " + log; fail(m.c_str()); }
  return s;
}
static GLuint program(const std::string& vs, const std::string& fs, const char* what) {
  GLuint p = glCreateProgram();
  glAttachShader(p, compile(GL_VERTEX_SHADER, vs, what)); glAttachShader(p, compile(GL_FRAGMENT_SHADER, fs, what));
  glLinkProgram(p); GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[4096]; glGetProgramInfoLog(p, 4096, nullptr, log); std::string m = std::string(what) + " link: " + log; fail(m.c_str()); }
  return p;
}
static GLint U(GLuint p, const char* n) { return glGetUniformLocation(p, n); }

// ---- fixed camera: identical maths to the HTML files ----
struct V3 { double x, y, z; };
static V3 nrm(V3 a) { double l = std::sqrt(a.x*a.x + a.y*a.y + a.z*a.z); return { a.x/l, a.y/l, a.z/l }; }
static V3 crs(V3 a, V3 b) { return { a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x }; }
static V3 addk(V3 a, V3 b, double k) { return { a.x + b.x*k, a.y + b.y*k, a.z + b.z*k }; }
static V3 mul(V3 a, double k) { return { a.x*k, a.y*k, a.z*k }; }
struct Cam { float pos[3], right[3], up[3], fwd[3], tanHalf; };
static Cam makeCam() {
  const double R = 3.14159265358979 / 180.0;
  double el = cf("elevationDeg")*R, az = cf("azimuthDeg")*R, D = cf("distance");
  V3 pos = { D*cos(el)*sin(az), D*sin(el), D*cos(el)*cos(az) };
  V3 fwd = nrm(mul(pos, -1)), right = nrm(crs(fwd, {0,1,0})), up = crs(right, fwd);
  fwd = nrm(addk(addk(fwd, right, -cf("lookOffsetX")*0.4), up, -cf("lookOffsetY")*0.4));
  right = nrm(crs(fwd, {0,1,0})); up = crs(right, fwd);
  double cr = cos(cf("rollDeg")*R), sr = sin(cf("rollDeg")*R);
  V3 rR = addk(mul(right, cr), up, sr), rU = addk(mul(up, cr), right, -sr);
  Cam c; c.pos[0]=(float)pos.x; c.pos[1]=(float)pos.y; c.pos[2]=(float)pos.z;
  c.right[0]=(float)rR.x; c.right[1]=(float)rR.y; c.right[2]=(float)rR.z;
  c.up[0]=(float)rU.x; c.up[1]=(float)rU.y; c.up[2]=(float)rU.z;
  c.fwd[0]=(float)fwd.x; c.fwd[1]=(float)fwd.y; c.fwd[2]=(float)fwd.z;
  c.tanHalf = (float)tan(cf("fovDeg")*R/2); return c;
}
static void setCam(GLuint p, const Cam& c) {
  glUniform3fv(U(p, "uPos"), 1, c.pos); glUniform3fv(U(p, "uRight"), 1, c.right);
  glUniform3fv(U(p, "uUp"), 1, c.up); glUniform3fv(U(p, "uFwd"), 1, c.fwd); glUniform1f(U(p, "uTanHalf"), c.tanHalf);
}

static GLuint g_out = 0;   // the persistent full-size canvas every frame is drawn into (only the moving part is redrawn); copied to the window each frame

static GLuint mkTex(int unit, GLint internal, GLenum fmt, GLenum type, int w, int h, GLint filter, const void* data = nullptr) {
  GLuint t; glGenTextures(1, &t); glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t);
  glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, data);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  return t;
}

// ---- the two kinds of renderer ----
struct Renderer {
  virtual ~Renderer() {}
  virtual void resize(int W, int H) = 0;
  // phase 0..1 inside the loop. full = redraw everything; otherwise only the part that moves (the disk) is redrawn, plus
  // one horizontal strip (band of bands) of the sky, so the whole sky refreshes smoothly over a few seconds without a burst.
  virtual void draw(double phase, int W, int H, bool full, int band = 0, int bands = 1) = 0;
  double fps = 15;
};

// Standard / HD / NASA: ray-trace once into two textures, then paint the moving disk each frame.
struct Baked : Renderer {
  GLuint geo = 0, drw = 0, texA = 0, texB = 0, fboBake = 0, fboScene = 0, texScene = 0; int w = 0, h = 0; Cam cam;
  int rx0 = 0, ry0 = 0, rx1 = 0, ry1 = 0;   // the part of the picture that moves (everything the disk can touch), in scene pixels
  std::string vert, geoSrc, fragSrc;
  Baked(const std::string& dir) {
    vert = readFile(dir + "\\vert.glsl"); geoSrc = readFile(dir + "\\geo.glsl"); fragSrc = readFile(dir + "\\frag.glsl");
    cam = makeCam(); fps = cf("fps");
    geo = program(vert, geoSrc, "geo"); drw = program(vert, fragSrc, "frag");
  }
  void resize(int W, int H) override {
    w = std::min((int)std::lround(W * cf("renderScale")), (int)cf("maxWidth")); h = (int)std::lround((double)w * H / W);
    if (texA) { glDeleteTextures(1, &texA); glDeleteTextures(1, &texB); glDeleteTextures(1, &texScene); glDeleteFramebuffers(1, &fboBake); glDeleteFramebuffers(1, &fboScene); }
    texA = mkTex(0, GL_RGBA16UI, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, w, h, GL_NEAREST);   // integer textures need NEAREST
    texB = mkTex(1, GL_RGBA, GL_RGBA, GL_UNSIGNED_BYTE, w, h, GL_NEAREST);
    texScene = mkTex(7, GL_RGBA, GL_RGBA, GL_UNSIGNED_BYTE, w, h, GL_LINEAR);
    glGenFramebuffers(1, &fboBake); glBindFramebuffer(GL_FRAMEBUFFER, fboBake);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texA, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, texB, 0);
    GLenum bufs[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 }; glDrawBuffers(2, bufs);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fail("bake framebuffer incomplete");
    glViewport(0, 0, w, h); glUseProgram(geo); glUniform2f(U(geo, "uRes"), (float)w, (float)h); setCam(geo, cam);
    glDrawArrays(GL_TRIANGLES, 0, 3);                       // the one and only ray-tracing pass
    // Find where the disk can appear: any pixel with a disk hit. Only that box has to be redrawn every frame;
    // the sky outside it only twinkles, which is refreshed rarely. Edges are aligned so the stretch to the screen stays exact.
    {
      std::vector<unsigned short> hit((size_t)w * h * 4); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texA);
      glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA_INTEGER, GL_UNSIGNED_SHORT, hit.data());
      int x0 = w, y0 = h, x1 = -1, y1 = -1;
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const unsigned short* p = &hit[((size_t)y * w + x) * 4]; if (p[0] || p[2]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); } }
      if (x1 < 0) { x0 = 0; y0 = 0; x1 = w - 1; y1 = h - 1; }
      int a = w, b = W; while (b) { int t = a % b; a = b; b = t; }   // gcd(w, W)
      int step = w / a;                                              // source step that maps to a whole number of screen pixels
      auto down = [&](int v) { return std::max(0, (v / step) * step); }; auto up = [&](int v, int lim) { return std::min(lim, ((v + step - 1) / step) * step); };
      rx0 = down(x0 - 8); ry0 = down(y0 - 8); rx1 = up(x1 + 9, w); ry1 = up(y1 + 9, h);
      glBindFramebuffer(GL_FRAMEBUFFER, fboBake);
    }
    glGenFramebuffers(1, &fboScene); glBindFramebuffer(GL_FRAMEBUFFER, fboScene);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texScene, 0);
    GLenum one = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &one);
    glUseProgram(drw); glUniform2f(U(drw, "uRes"), (float)w, (float)h); glUniform1f(U(drw, "uSpin"), (float)cf("spin"));
    glUniform1i(U(drw, "uA"), 0); glUniform1i(U(drw, "uB"), 1);
  }
  void part(int x0, int y0, int x1, int y1, int W, int H) {   // redraw one rectangle of the scene and copy it to the screen
    glBindFramebuffer(GL_FRAMEBUFFER, fboScene); glEnable(GL_SCISSOR_TEST); glScissor(x0, y0, x1 - x0, y1 - y0);
    glDrawArrays(GL_TRIANGLES, 0, 3); glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fboScene); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_out);
    glBlitFramebuffer(x0, y0, x1, y1, (int)((long long)x0 * W / w), (int)((long long)y0 * H / h), (int)((long long)x1 * W / w), (int)((long long)y1 * H / h), GL_COLOR_BUFFER_BIT, GL_LINEAR);
  }
  void draw(double phase, int W, int H, bool full, int band, int bands) override {
    glBindFramebuffer(GL_FRAMEBUFFER, fboScene); glViewport(0, 0, w, h); glUseProgram(drw); glUniform1f(U(drw, "uPhase"), (float)phase);
    if (full) { glDrawArrays(GL_TRIANGLES, 0, 3); glBindFramebuffer(GL_READ_FRAMEBUFFER, fboScene); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_out);
                glBlitFramebuffer(0, 0, w, h, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_LINEAR); return; }   // smooth stretch to the screen
    part(rx0, ry0, rx1, ry1, W, H);                                         // the disk, every frame
    int g = h, b2 = H; while (b2) { int t = g % b2; g = b2; b2 = t; } int sy = h / g;   // vertical step that maps to whole screen rows
    int y0 = ((long long)band * h / bands) / sy * sy, y1 = band == bands - 1 ? h : ((long long)(band + 1) * h / bands) / sy * sy;
    if (y1 > y0) part(0, y0, w, y1, W, H);                                  // plus this frame's strip of the sky
  }
};

// ASCII: ray-march one sample per half cell, then turn each cell into a character from a GDI-drawn atlas.
struct Ascii : Renderer {
  GLuint p1 = 0, p2 = 0, texCells = 0, texAtlas = 0, fbo = 0; Cam cam; int sx0 = 0, sy0 = 0, sx1 = 1, sy1 = 1;
  /* screen box that holds the moving disk */  int cw = 8, ch = 16, cols = 1, rows = 1; std::wstring ramp;
  Ascii(const std::string& dir) {
    std::string v = readFile(dir + "\\vert.glsl");
    p1 = program(v, readFile(dir + "\\frag.glsl"), "pass1"); p2 = program(v, readFile(dir + "\\frag2.glsl"), "pass2");
    cam = makeCam(); fps = cf("fps");
    std::string r = cfg["ramp"]; ramp.assign(r.begin(), r.end());
  }
  void resize(int W, int H) override {
    ch = std::max(8, (int)std::lround((double)H / cf("rows"))); cw = std::max(4, (int)std::lround(ch * 0.55));
    cols = (W + cw - 1) / cw; rows = (H + ch - 1) / ch; int n = (int)ramp.size();
    rectKnown = false;
    if (texCells) { glDeleteTextures(1, &texCells); glDeleteTextures(1, &texAtlas); glDeleteFramebuffers(1, &fbo); }
    // Glyph atlas: one row, one cell per ramp character, drawn once with GDI (white on black, grey anti-aliasing).
    int aw = cw * n; HDC dc = CreateCompatibleDC(nullptr); BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = aw; bi.bmiHeader.biHeight = -ch; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr; HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); SelectObject(dc, bm);
    HFONT f = CreateFontW(-(int)(ch * 0.9), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    SelectObject(dc, f); SetBkColor(dc, 0); SetTextColor(dc, 0xFFFFFF); SetBkMode(dc, OPAQUE);
    RECT all = { 0, 0, aw, ch }; HBRUSH bk = CreateSolidBrush(0); FillRect(dc, &all, bk); DeleteObject(bk);
    for (int i = 0; i < n; i++) { RECT r = { i * cw, 0, (i + 1) * cw, ch }; DrawTextW(dc, &ramp[i], 1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); }
    GdiFlush(); std::vector<unsigned char> a8((size_t)aw * ch); const unsigned char* px = (const unsigned char*)bits;
    for (size_t i = 0; i < a8.size(); i++) a8[i] = px[i * 4 + 1];
    DeleteObject(f); DeleteObject(bm); DeleteDC(dc);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    texCells = mkTex(0, GL_RGBA, GL_RGBA, GL_UNSIGNED_BYTE, cols * 2, rows * 2, GL_LINEAR);   // 2x2 samples per cell
    texAtlas = mkTex(1, GL_R8, GL_RED, GL_UNSIGNED_BYTE, aw, ch, GL_NEAREST, a8.data());
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texCells, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fail("ascii framebuffer incomplete");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(p1); setCam(p1, cam); glUniform1f(U(p1, "uSpin"), (float)cf("spin"));
    glUniform2f(U(p1, "uRes"), (float)W, (float)H); glUniform2f(U(p1, "uCell"), cw / 2.0f, ch / 2.0f);
    glUseProgram(p2); glUniform1i(U(p2, "uCells"), 0); glUniform1i(U(p2, "uAtlas"), 1);
    glUniform2f(U(p2, "uCell"), (float)cw, (float)ch); glUniform1f(U(p2, "uLevels"), (float)n); glUniform2f(U(p2, "uGrid"), (float)cols, (float)rows);
  }
  bool rectKnown = false;
  void draw(double phase, int W, int H, bool full, int band, int bands) override {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, cols * 2, rows * 2);
    glUseProgram(p1); glUniform1f(U(p1, "uPhase"), (float)phase); glDrawArrays(GL_TRIANGLES, 0, 3);
    if (!rectKnown) {   // first frame: find the cells that hold the disk and its halo (anything that is not empty sky)
      std::vector<unsigned char> px((size_t)cols * 2 * rows * 2 * 4); glReadPixels(0, 0, cols * 2, rows * 2, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
      int x0 = cols, y0 = rows, x1 = -1, y1 = -1;
      for (int y = 0; y < rows * 2; y++) for (int x = 0; x < cols * 2; x++) { const unsigned char* p = &px[((size_t)y * cols * 2 + x) * 4]; if (std::max(p[0], std::max(p[1], p[2])) > 3) { x0 = std::min(x0, x / 2); x1 = std::max(x1, x / 2); y0 = std::min(y0, y / 2); y1 = std::max(y1, y / 2); } }
      if (x1 < 0) { x0 = 0; y0 = 0; x1 = cols - 1; y1 = rows - 1; }
      sx0 = std::max(0, (x0 - 2) * cw); sy0 = std::max(0, (y0 - 2) * ch); sx1 = std::min(W, (x1 + 3) * cw); sy1 = std::min(H, (y1 + 3) * ch); rectKnown = true;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, g_out); glViewport(0, 0, W, H);
    glUseProgram(p2); glUniform1f(U(p2, "uPhase"), (float)phase);
    if (full) { glDrawArrays(GL_TRIANGLES, 0, 3); return; }
    glEnable(GL_SCISSOR_TEST);
    glScissor(sx0, sy0, sx1 - sx0, sy1 - sy0); glDrawArrays(GL_TRIANGLES, 0, 3);              // the disk, every frame
    int r0 = (long long)band * rows / bands, r1 = (long long)(band + 1) * rows / bands;      // plus this frame's rows of sky
    if (r1 > r0) { glScissor(0, r0 * ch, W, (r1 - r0) * ch); glDrawArrays(GL_TRIANGLES, 0, 3); }
    glDisable(GL_SCISSOR_TEST);
  }
};

// ---- window plumbing ----
static HWND g_wnd, g_host; static HDC g_dc; static HGLRC g_rc; static int g_W = 1920, g_H = 1080;
static bool g_windowMode = false, g_always = false, g_bench = false, g_benchFull = false, g_trace = false;
 static UINT g_taskbarCreated = 0; static bool g_reattach = false;

// The host is a child of Progman, so FindWindow (top-level windows only) cannot find it.
static HWND findHost() {
  HWND prog = FindWindowW(L"Progman", nullptr);
  HWND w = prog ? FindWindowExW(prog, nullptr, L"BlackHoleWallpaperHost", nullptr) : nullptr;
  return w ? w : FindWindowW(L"BlackHoleWallpaperHost", nullptr);
}

static bool g_userQuit = false;   // true when --stop (WM_CLOSE) asked us to end; a destroy without it means Explorer went away

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_CLOSE) { g_userQuit = true; PostQuitMessage(0); return 0; }
  if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
  if (m == WM_ERASEBKGND) return 1;
  if (m == g_taskbarCreated && m) { g_reattach = true; return 0; }          // Explorer restarted: attach again
  if (m == WM_DISPLAYCHANGE) { g_reattach = true; return 0; }
  return DefWindowProcW(h, m, w, l);
}

// Put our window behind the desktop icons. On Windows 11 24H2 the layout is: Progman holds SHELLDLL_DefView (icons)
// on top and a WorkerW below it. Wallpaper windows are children of Progman placed right under the icons.
static void attachToDesktop(HWND wnd) {
  HWND prog = FindWindowW(L"Progman", nullptr);
  if (GetParent(wnd) != prog) {                                              // after an Explorer restart the old parent is gone
    SendMessageTimeoutW(prog, 0x052C, 0xD, 1, SMTO_NORMAL, 1000, nullptr);
    SetParent(wnd, prog);
  }
  HWND defView = FindWindowExW(prog, nullptr, L"SHELLDLL_DefView", nullptr);
  UINT fl = SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED;
  // Normal: just below the icons (SHELLDLL_DefView) and above everything else in the wallpaper layer.
  SetWindowPos(wnd, defView ? defView : HWND_BOTTOM, 0, 0, g_W, g_H, fl);
}

// True while something else has the focus (a normal app window): then the wallpaper is hidden behind it, so skip drawing.
static bool desktopVisible() {
  HWND fg = GetForegroundWindow(); if (!fg) return true;
  if (IsIconic(fg) || !IsWindowVisible(fg)) return true;                      // e.g. after Show desktop: nothing is covering the wallpaper
  wchar_t cls[64] = {}; GetClassNameW(fg, cls, 64);
  return !wcscmp(cls, L"Progman") || !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Shell_TrayWnd") || !wcscmp(cls, L"Shell_SecondaryTrayWnd")
      || !wcscmp(cls, L"TopLevelWindowForOverflowXamlIsland") || !wcscmp(cls, L"XamlExplorerHostIslandWindow") || fg == g_wnd;
}

static void createGL() {
  PIXELFORMATDESCRIPTOR pfd = { sizeof(pfd), 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER | 0x00008000 /*PFD_SUPPORT_COMPOSITION: let DWM compose this window*/, PFD_TYPE_RGBA, 32, 0,0,0,0,0,0,0,0,0,0,0,0,0, 0, 0, 0, PFD_MAIN_PLANE, 0,0,0,0 };
  g_dc = GetDC(g_wnd); int pf = ChoosePixelFormat(g_dc, &pfd); SetPixelFormat(g_dc, pf, &pfd);
  HGLRC tmp = wglCreateContext(g_dc); wglMakeCurrent(g_dc, tmp);
  auto create = (PFN_wglCreateContextAttribsARB)wglGetProcAddress("wglCreateContextAttribsARB");
  int attrs[] = { 0x2091, 3, 0x2092, 3, 0x9126, 1, 0 };                     // GL 3.3 core
  g_rc = create ? create(g_dc, nullptr, attrs) : nullptr; if (!g_rc) fail("OpenGL 3.3 is not available");
  wglMakeCurrent(nullptr, nullptr); wglDeleteContext(tmp); wglMakeCurrent(g_dc, g_rc);
  loadGL();
  auto swap = (PFN_wglSwapIntervalEXT)wglGetProcAddress("wglSwapIntervalEXT"); if (swap) swap(1);
}

static void saveBmp(const char* path, int W, int H) {
  std::vector<unsigned char> px((size_t)W * H * 4); glReadBuffer(GL_BACK); glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, W, H, GL_BGRA, GL_UNSIGNED_BYTE, px.data());
  BITMAPFILEHEADER fh = { 0x4D42, (DWORD)(54 + px.size()), 0, 0, 54 }; BITMAPINFOHEADER ih = { sizeof(ih), W, H, 1, 32, BI_RGB, (DWORD)px.size(), 0, 0, 0, 0 };
  FILE* f = fopen(path, "wb"); fwrite(&fh, sizeof(fh), 1, f); fwrite(&ih, sizeof(ih), 1, f); fwrite(px.data(), 1, px.size(), f); fclose(f);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);   // otherwise Windows scales and blurs the picture
  int argc; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  std::wstring ver = L"nasa", shot; bool stop = false;
  for (int i = 1; i < argc; i++) {
    std::wstring a = argv[i];
    if (a == L"--window") g_windowMode = true; else if (a == L"--stop") stop = true; else if (a == L"--always") g_always = true; else if (a == L"--bench") g_bench = true; else if (a == L"--trace") g_trace = true; else if (a == L"--benchfull") { g_bench = true; g_benchFull = true; }
    else if (a == L"--shot" && i + 1 < argc) shot = argv[++i]; else ver = a;
  }
  if (stop) { HWND w = findHost(); if (w) PostMessageW(w, WM_CLOSE, 0, 0); return 0; }
  if (!g_windowMode && shot.empty()) {                                       // only one copy on the desktop at a time
    HANDLE mx = CreateMutexW(nullptr, TRUE, L"BlackHoleWallpaperHostMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) { HWND w = findHost(); if (w) PostMessageW(w, WM_CLOSE, 0, 0); Sleep(800); }
    (void)mx;
  }
  wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH); std::wstring dir = exe; dir = dir.substr(0, dir.find_last_of(L'\\'));
  std::string d = std::string(dir.begin(), dir.end()) + "\\data\\" + std::string(ver.begin(), ver.end());
  loadCfg(d);
  g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
  WNDCLASSW wc = {}; wc.lpfnWndProc = WndProc; wc.hInstance = hi; wc.lpszClassName = L"BlackHoleWallpaperHost"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc);
  bool offscreen = !shot.empty();
  if (g_windowMode || offscreen) { g_W = offscreen ? 1920 : 1280; g_H = offscreen ? 1080 : 720; }
  else { g_W = GetSystemMetrics(SM_CXSCREEN); g_H = GetSystemMetrics(SM_CYSCREEN); }
  DWORD style = (g_windowMode || offscreen) ? WS_OVERLAPPEDWINDOW : WS_POPUP;
  RECT rc = { 0, 0, g_W, g_H }; if (style == WS_OVERLAPPEDWINDOW) AdjustWindowRect(&rc, style, FALSE);
  if (!g_windowMode && !offscreen) {
    // At logon this can start before the shell exists: wait for it (up to a minute) instead of failing.
    HWND prog = nullptr; for (int i = 0; i < 240 && !(prog = FindWindowW(L"Progman", nullptr)); i++) Sleep(250);
    if (!prog) return 1;
    for (int i = 0; i < 40 && !FindWindowExW(prog, nullptr, L"SHELLDLL_DefView", nullptr); i++) Sleep(250);
    SendMessageTimeoutW(prog, 0x052C, 0xD, 1, SMTO_NORMAL, 1000, nullptr);     // ask Explorer to prepare the wallpaper layer
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Black hole wallpaper",
                            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN, 0, 0, g_W, g_H, prog, nullptr, hi, nullptr);
    SetLayeredWindowAttributes(g_wnd, 0, 255, LWA_ALPHA);
  } else
  g_wnd = CreateWindowExW(0, wc.lpszClassName, L"Black hole wallpaper", style, 100, 100, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, hi, nullptr);
  if (!g_wnd) return 1;
  g_host = g_wnd;
  if (!g_windowMode && !offscreen) {
    // The desktop layer only composes children of a layered host window (like Lively's). So the host is a plain layered window and
    // the OpenGL surface lives in a child window inside it.
    g_wnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, g_W, g_H, g_host, nullptr, hi, nullptr);
  }
  createGL();
  GLuint vao; glGenVertexArrays(1, &vao); glBindVertexArray(vao); glDisable(GL_DEPTH_TEST);
  Renderer* r = (ver == L"ascii") ? (Renderer*)new Ascii(d) : (Renderer*)new Baked(d);
  // Persistent canvas: the renderer redraws only the moving part into it, and every frame it is copied whole to the window and
  // swapped, so Windows always gets a proper present (single-buffered drawing reached the screen in bursts).
  GLuint canvasTex = 0;
  auto makeCanvas = [&]() {
    if (canvasTex) { glDeleteTextures(1, &canvasTex); glDeleteFramebuffers(1, &g_out); }
    canvasTex = mkTex(6, GL_RGBA, GL_RGBA, GL_UNSIGNED_BYTE, g_W, g_H, GL_NEAREST);
    glGenFramebuffers(1, &g_out); glBindFramebuffer(GL_FRAMEBUFFER, g_out);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, canvasTex, 0);
    GLenum one = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &one); glBindFramebuffer(GL_FRAMEBUFFER, 0);
  };
  auto present = [&]() {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, g_out); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, g_W, g_H, 0, 0, g_W, g_H, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  };
  makeCanvas(); r->resize(g_W, g_H);
  LARGE_INTEGER fq, t0; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0);
  auto phaseNow = [&]() { LARGE_INTEGER n; QueryPerformanceCounter(&n); double s = (double)(n.QuadPart - t0.QuadPart) / fq.QuadPart + 8.0; return fmod(s, cf("loopSeconds")) / cf("loopSeconds"); };
  if (offscreen) {                                                           // one frame to a file, for checking the look
    glViewport(0, 0, g_W, g_H); r->draw(0.0 + 8.0 / cf("loopSeconds"), g_W, g_H, true); present(); saveBmp(std::string(shot.begin(), shot.end()).c_str(), g_W, g_H); return 0;
  }
  if (g_bench) {                                                             // time N frames back to back (no vsync) and write the average
    auto swap = (PFN_wglSwapIntervalEXT)wglGetProcAddress("wglSwapIntervalEXT"); if (swap) swap(0);
    glViewport(0, 0, g_W, g_H); for (int i = 0; i < 10; i++) { r->draw(0.1, g_W, g_H, true); present(); SwapBuffers(g_dc); } glFinish();
    LARGE_INTEGER a, b; QueryPerformanceCounter(&a); const int N = 150;
    for (int i = 0; i < N; i++) { glViewport(0, 0, g_W, g_H); r->draw(i / (double)N, g_W, g_H, g_benchFull, i % 36, 36); present(); SwapBuffers(g_dc); } glFinish();
    QueryPerformanceCounter(&b); double ms = 1000.0 * (b.QuadPart - a.QuadPart) / fq.QuadPart / N;
    FILE* f = fopen("bench.txt", "a"); if (f) { fprintf(f, "%ls: %.2f ms/frame\n", ver.c_str(), ms); fclose(f); } return 0;
  }
  if (!g_windowMode) attachToDesktop(g_host); else ShowWindow(g_wnd, SW_SHOW);
  // Frame pacing. A plain timer ticks every 15.6 ms at best, so frames at 12 fps arrive 66 to 100 ms apart and the motion judders.
  // Instead: a high-resolution timer, and every frame is aimed at a screen refresh (vblank) a whole number of refreshes after the
  // last one, so the spacing is exact (for example every 5th refresh at 60 Hz = 12 fps). The draw starts a few ms before the vblank.
  HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
  if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
  long long lastVB = 0; int everyN = 0; const long long lead = fq.QuadPart * 6 / 1000;
  auto qpcNow = [&]() { LARGE_INTEGER n; QueryPerformanceCounter(&n); return (long long)n.QuadPart; };
  auto schedule = [&]() {
    DWM_TIMING_INFO ti = {}; ti.cbSize = sizeof(ti); long long now = qpcNow(), target;
    if (SUCCEEDED(DwmGetCompositionTimingInfo(nullptr, &ti)) && ti.qpcRefreshPeriod > 0) {
      long long per = (long long)ti.qpcRefreshPeriod, vb = (long long)ti.qpcVBlank;
      if (!everyN) everyN = std::max(1, (int)std::lround((double)fq.QuadPart / per / r->fps));   // refreshes per frame
      long long want = (lastVB ? lastVB : now) + everyN * per;
      if (want < now + lead) { long long k = (now + lead - vb + per - 1) / per; want = vb + k * per; }   // fell behind: next refresh we can make
      long long k = (long long)std::llround((double)(want - vb) / per); target = vb + k * per; lastVB = target;   // snap to the refresh grid
    } else { target = (lastVB ? lastVB : now) + (long long)(fq.QuadPart / r->fps); lastVB = target; }
    long long dueQ = std::max(0LL, target - lead - now); LARGE_INTEGER due; due.QuadPart = -(dueQ * 10000000LL / fq.QuadPart);
    SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
  };
  schedule();
  bool visible = true; DWORD lastCheck = 0; bool needFirst = true; unsigned frameNo = 0; unsigned fullEvery = (unsigned)std::lround(r->fps * 3);
  for (;;) {
    DWORD wr = MsgWaitForMultipleObjects(1, &timer, FALSE, INFINITE, QS_ALLINPUT);
    MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { if (msg.message == WM_QUIT) goto done; TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_reattach) { g_reattach = false; if (!g_windowMode) { g_W = GetSystemMetrics(SM_CXSCREEN); g_H = GetSystemMetrics(SM_CYSCREEN); attachToDesktop(g_host); makeCanvas(); r->resize(g_W, g_H); needFirst = true; } }
    if (wr != WAIT_OBJECT_0) continue;
    schedule();                                                              // aim the next frame before doing this one
    DWORD now = GetTickCount();
    if (!g_windowMode && !g_always && now - lastCheck > 400) { lastCheck = now; bool v = desktopVisible(); if (v && !visible) needFirst = true; visible = v; }
    if (!visible) continue;                                                  // covered by another app: no GPU work at all
    bool full = needFirst;                                    // after a pause or restart redraw everything once
    int band = (int)(frameNo++ % fullEvery);                 // otherwise the disk every frame and one strip of the sky, so the sky is refreshed every few seconds without a burst
    needFirst = false;
    LARGE_INTEGER ta, tb; QueryPerformanceCounter(&ta);
    glViewport(0, 0, g_W, g_H); r->draw(phaseNow(), g_W, g_H, full, band, (int)fullEvery);
    present(); SwapBuffers(g_dc);
    if (g_trace) {                                                           // real pacing: interval between frames and the cost of each draw call
      QueryPerformanceCounter(&tb); glFinish(); LARGE_INTEGER tc; QueryPerformanceCounter(&tc);
      static double prev = 0; static std::vector<double> ivl, cost; static std::vector<double> fullCost; double now_ = 1000.0 * ta.QuadPart / fq.QuadPart;
      if (prev) ivl.push_back(now_ - prev); prev = now_; double c = 1000.0 * (tc.QuadPart - ta.QuadPart) / fq.QuadPart; (full ? fullCost : cost).push_back(c);
      if (ivl.size() >= 150) {
        double mx = 0, sum = 0; for (double v : ivl) { mx = std::max(mx, v); sum += v; } double cm = 0, cs = 0; for (double v : cost) { cm = std::max(cm, v); cs += v; } double fm = 0; for (double v : fullCost) fm = std::max(fm, v);
        FILE* f = fopen("trace.txt", "a"); if (f) { fprintf(f, "%ls: interval avg %.1f max %.1f ms | partial draw avg %.2f max %.2f ms (%zu) | full draw max %.2f ms (%zu)\n", ver.c_str(), sum / ivl.size(), mx, cs / std::max<size_t>(1, cost.size()), cm, cost.size(), fm, fullCost.size()); fclose(f); }
        return 0;
      }
    }
  }
done:
  // Explorer restarted (or crashed): our window was a child of its desktop window and went with it. Start a fresh copy that
  // waits for the new shell. An explicit --stop sets g_userQuit and is respected.
  if (!g_userQuit && !g_windowMode && shot.empty()) {
    wchar_t self[MAX_PATH]; GetModuleFileNameW(nullptr, self, MAX_PATH); std::wstring cmd = L"\"" + std::wstring(self) + L"\" " + ver; if (g_always) cmd += L" --always";
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {}; Sleep(2000);
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
  }
  return 0;
}
