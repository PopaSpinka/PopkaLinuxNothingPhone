// Surfaceless EGL. Import each Iris OUTPUT buffer as linear ABGR8888 and
// pack the desktop into it with the same BT.709 shaders as Pixel.
#include "nv12_pack.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2ext.h>
#include <libdrm/drm_fourcc.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static Nv12Packer packer;
static GLuint src, scene, canvas, original, targets[32];
static int width, height;

static GLuint framebuffer(GLuint tex)
{
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE ? fbo : 0;
}

static GLuint texture(const void *pixels)
{
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    return tex;
}

extern "C" int gpu_init(int fd, int count, int w, int h, int pitch, int rows, const void *rgba)
{
    width = w;
    height = h;
    if (pitch % 4 || rows % 2 || count > 32) return -1;
    EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (!eglInitialize(d, nullptr, nullptr)) return -1;
    const EGLint opts[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, opts);
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) return -1;
    const char *renderer = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    if (!renderer || strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe")) return -1;
    fprintf(stderr, "GPU %s, pitch %d, Y rows %d\n", renderer, pitch, rows);
    auto bind = reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(
        eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    if (!bind) return -1;
    glDisable(GL_DITHER);
    src = texture(rgba);
    original = framebuffer(src);
    scene = texture(rgba);
    canvas = framebuffer(scene);
    if (!original || !canvas) return -1;
    for (int i = 0; i < count; ++i) {
        v4l2_exportbuffer exp{};
        exp.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        exp.index = i;
        exp.flags = O_RDWR | O_CLOEXEC;
        if (ioctl(fd, VIDIOC_EXPBUF, &exp)) { perror("EXPBUF"); return -1; }
        const EGLAttrib attrs[] = {
            EGL_WIDTH, pitch / 4, EGL_HEIGHT, rows * 3 / 2,
            EGL_LINUX_DRM_FOURCC_EXT, DRM_FORMAT_ABGR8888,
            EGL_DMA_BUF_PLANE0_FD_EXT, exp.fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
            EGL_DMA_BUF_PLANE0_PITCH_EXT, pitch,
            EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, DRM_FORMAT_MOD_LINEAR,
            EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, 0, EGL_NONE
        };
        EGLImage image = eglCreateImage(d, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attrs);
        close(exp.fd);
        if (!image) { fprintf(stderr, "EGLImage %x\n", eglGetError()); return -1; }
        GLuint tex;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        bind(GL_TEXTURE_2D, image);
        eglDestroyImage(d, image);
        targets[i] = framebuffer(tex);
        if (!targets[i] || glGetError()) return -1;
    }
    return packer.init(w, h, pitch, rows, size_t(pitch) * rows * 3 / 2, pitch / 4) ? 0 : -1;
}

extern "C" int gpu_frame(int i, int dx)
{
    int x = width / 8 & ~1, y = height / 4 & ~1, end = x + (width / 2 & ~1);
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, original);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, canvas);
    glBlitFramebuffer(x+dx, y, end+dx, 3*y, x, y, end, 3*y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    packer.pack(scene, false, targets[i]);
    glFinish(); // Conservative ordering for the probe, no CPU readback.
    return glGetError() == GL_NO_ERROR ? 0 : -1;
}
