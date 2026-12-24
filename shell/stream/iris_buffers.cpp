// Linear GBM allocation for Iris. The producer and V4L2 share the same fd.
#include "gralloc_buffer.h"
#include <gbm.h>
#include <GLES2/gl2ext.h>
#include <fcntl.h>
#include <unistd.h>

namespace {
struct RenderNode {
    int fd = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
    gbm_device *dev = fd < 0 ? nullptr : gbm_create_device(fd);
    ~RenderNode() {
        if (dev) gbm_device_destroy(dev);
        if (fd >= 0) close(fd);
    }
};
}
bool grallocAllocateLinear(GrallocBuffer &b, size_t bytes, int width, int)
{
    static RenderNode node;
    if (!node.dev || width <= 0 || bytes % (width * 4)) return false;
    const int height = bytes / (width * 4);
    gbm_bo *bo = gbm_bo_create(node.dev, width, height, GBM_FORMAT_ABGR8888,
                               GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR);
    if (!bo) return false;
    b.stride = gbm_bo_get_stride(bo) / 4;
    b.size = size_t(b.stride) * 4 * height;
    b.fd = gbm_bo_get_fd(bo);
    gbm_bo_destroy(bo);
    return b.fd >= 0 && b.stride == width;
}

bool grallocBindGl(GrallocBuffer &b, EGLDisplay dpy)
{
    const EGLAttrib attrs[] = {
        EGL_WIDTH, b.stride, EGL_HEIGHT, EGLAttrib(b.size / (b.stride * 4)),
        EGL_LINUX_DRM_FOURCC_EXT, GBM_FORMAT_ABGR8888,
        EGL_DMA_BUF_PLANE0_FD_EXT, b.fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
        EGL_DMA_BUF_PLANE0_PITCH_EXT, b.stride * 4,
        EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, 0, EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, 0, EGL_NONE
    };
    b.image = eglCreateImage(dpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attrs);
    auto bind = reinterpret_cast<PFNGLEGLIMAGETARGETTEXTURE2DOESPROC>(
        eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    if (!b.image || !bind) return false;
    glGenTextures(1, &b.texture);
    glBindTexture(GL_TEXTURE_2D, b.texture);
    bind(GL_TEXTURE_2D, b.image);
    glGenFramebuffers(1, &b.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, b.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, b.texture, 0);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

void grallocFree(GrallocBuffer &b, EGLDisplay dpy)
{
    if (b.fbo) glDeleteFramebuffers(1, &b.fbo);
    if (b.texture) glDeleteTextures(1, &b.texture);
    if (b.image) eglDestroyImage(dpy, b.image);
    if (b.fd >= 0) close(b.fd);
    b = {};
}
