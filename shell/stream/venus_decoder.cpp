#include "venus_decoder.h"

#include <linux/videodev2.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

namespace {

constexpr const char *kDevice = "/dev/video/venus_dec";
constexpr uint32_t kIn = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;    // вход декодера: сжатое
constexpr uint32_t kOut = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;  // выход: кадры
constexpr int kReservedFd = 0, kReservedOffset = 1;
// события msm_vidc (V4L2_EVENT_MSM_VIDC_START = V4L2_EVENT_PRIVATE_START + 0x1000): размеры кадра — другие
constexpr uint32_t kEventStart = V4L2_EVENT_PRIVATE_START + 0x00001000;
constexpr uint32_t kEventSufficient = kEventStart + 2, kEventInsufficient = kEventStart + 3;

int xioctl(int fd, unsigned long req, void *arg)
{
    int r;
    do
        r = ioctl(fd, req, arg);
    while (r < 0 && errno == EINTR);
    return r;
}

} // namespace

VenusDecoder::~VenusDecoder()
{
    close();
}

bool VenusDecoder::open(int width, int height, bool hevc)
{
    m_hevc = hevc;
    m_fd = ::open(kDevice, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (m_fd < 0) {
        fprintf(stderr, "venus-dec: %s: %s\n", kDevice, strerror(errno));
        return false;
    }
    v4l2_format f{};
    f.type = kIn;
    f.fmt.pix_mp.width = width;
    f.fmt.pix_mp.height = height;
    f.fmt.pix_mp.pixelformat = hevc ? V4L2_PIX_FMT_HEVC : V4L2_PIX_FMT_H264;
    f.fmt.pix_mp.num_planes = 1;
    xioctl(m_fd, VIDIOC_S_FMT, &f);   // драйвер отвечает EINVAL, но формат принимает (разведка): проверяем G_FMT
    f = {};
    f.type = kIn;
    if (xioctl(m_fd, VIDIOC_G_FMT, &f) < 0 || f.fmt.pix_mp.pixelformat != (hevc ? V4L2_PIX_FMT_HEVC : V4L2_PIX_FMT_H264)) {
        fprintf(stderr, "venus-dec: формат входа не принят\n");
        return false;
    }
    m_bitstreamSize = f.fmt.pix_mp.plane_fmt[0].sizeimage;

    f = {};
    f.type = kOut;
    f.fmt.pix_mp.width = width;
    f.fmt.pix_mp.height = height;
    f.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12;
    f.fmt.pix_mp.num_planes = 1;
    if (xioctl(m_fd, VIDIOC_S_FMT, &f) < 0) {
        fprintf(stderr, "venus-dec: формат выхода: %s\n", strerror(errno));
        return false;
    }
    m_layout = VenusEncoder::nv12Layout(width, height);
    m_extradataSize = f.fmt.pix_mp.num_planes > 1 ? f.fmt.pix_mp.plane_fmt[1].sizeimage : 0;
    if (int(f.fmt.pix_mp.plane_fmt[0].bytesperline) != m_layout.stride || f.fmt.pix_mp.plane_fmt[0].sizeimage != m_layout.size) {
        fprintf(stderr, "venus-dec: раскладка NV12 не та, что ждали: строка %u, буфер %u\n",
                f.fmt.pix_mp.plane_fmt[0].bytesperline, f.fmt.pix_mp.plane_fmt[0].sizeimage);
        return false;
    }
    v4l2_control c{V4L2_CID_MIN_BUFFERS_FOR_CAPTURE, 0};
    m_minOutputs = xioctl(m_fd, VIDIOC_G_CTRL, &c) == 0 ? c.value : 14;
    for (uint32_t type : {kEventSufficient, kEventInsufficient, uint32_t(V4L2_EVENT_SOURCE_CHANGE)}) {
        v4l2_event_subscription s{};
        s.type = type;
        xioctl(m_fd, VIDIOC_SUBSCRIBE_EVENT, &s);
    }
    return true;
}

bool VenusDecoder::queueOutput(int index)
{
    v4l2_plane planes[2]{};
    planes[0].m.userptr = static_cast<unsigned long>(m_outputs[index].fd);
    planes[0].length = uint32_t(m_outputs[index].size);
    planes[0].reserved[kReservedFd] = uint32_t(m_outputs[index].fd);
    planes[0].reserved[kReservedOffset] = 0;
    const bool extra = m_extradataSize && size_t(index) < m_extradata.size();
    if (extra) {
        planes[1].m.userptr = static_cast<unsigned long>(m_extradata[index].fd);
        planes[1].length = uint32_t(m_extradataSize);
        planes[1].reserved[kReservedFd] = uint32_t(m_extradata[index].fd);
        planes[1].reserved[kReservedOffset] = 0;
    }
    v4l2_buffer b{};
    b.type = kOut;
    b.memory = V4L2_MEMORY_USERPTR;
    b.index = uint32_t(index);
    b.m.planes = planes;
    b.length = extra ? 2 : 1;
    if (xioctl(m_fd, VIDIOC_QBUF, &b) < 0) {
        fprintf(stderr, "venus-dec: выходной буфер %d: %s\n", index, strerror(errno));
        return false;
    }
    return true;
}

bool VenusDecoder::start(const std::vector<Buffer> &inputs, const std::vector<Buffer> &outputs,
                         const std::vector<Buffer> &extradata)
{
    m_inputs = inputs;
    m_outputs = outputs;
    m_extradata = extradata;
    for (auto [type, count] : {std::pair{kIn, inputs.size()}, std::pair{kOut, outputs.size()}}) {
        v4l2_requestbuffers r{};
        r.count = uint32_t(count);
        r.type = type;
        r.memory = V4L2_MEMORY_USERPTR;
        if (xioctl(m_fd, VIDIOC_REQBUFS, &r) < 0 || r.count < count) {
            fprintf(stderr, "venus-dec: буферы (%s): %s, дали %u из %zu\n", type == kIn ? "вход" : "выход",
                    strerror(errno), r.count, count);
            return false;
        }
    }
    for (uint32_t type : {kIn, kOut}) {
        uint32_t t = type;
        if (xioctl(m_fd, VIDIOC_STREAMON, &t) < 0) {
            fprintf(stderr, "venus-dec: запуск (%s): %s\n", type == kIn ? "вход" : "выход", strerror(errno));
            return false;
        }
    }
    for (size_t i = 0; i < m_outputs.size(); ++i)
        if (!queueOutput(int(i)))
            return false;
    m_streaming = true;
    return true;
}

bool VenusDecoder::decode(int input, size_t bytes, int64_t timestampUs)
{
    v4l2_plane plane{};
    plane.m.userptr = static_cast<unsigned long>(m_inputs[input].fd);
    plane.length = uint32_t(m_inputs[input].size);
    plane.bytesused = uint32_t(bytes);
    plane.reserved[kReservedFd] = uint32_t(m_inputs[input].fd);
    plane.reserved[kReservedOffset] = 0;
    v4l2_buffer b{};
    b.type = kIn;
    b.memory = V4L2_MEMORY_USERPTR;
    b.index = uint32_t(input);
    b.m.planes = &plane;
    b.length = 1;
    b.timestamp.tv_sec = timestampUs / 1000000;
    b.timestamp.tv_usec = timestampUs % 1000000;
    if (xioctl(m_fd, VIDIOC_QBUF, &b) < 0) {
        fprintf(stderr, "venus-dec: кадр в декодер: %s\n", strerror(errno));
        return false;
    }
    return true;
}

int VenusDecoder::takeFreeInput()
{
    v4l2_plane plane{};
    v4l2_buffer b{};
    b.type = kIn;
    b.memory = V4L2_MEMORY_USERPTR;
    b.m.planes = &plane;
    b.length = 1;
    return xioctl(m_fd, VIDIOC_DQBUF, &b) < 0 ? -1 : int(b.index);
}

bool VenusDecoder::takeFrame(Frame &out)
{
    v4l2_plane planes[2]{};
    v4l2_plane &plane = planes[0];
    v4l2_buffer b{};
    b.type = kOut;
    b.memory = V4L2_MEMORY_USERPTR;
    b.m.planes = planes;
    b.length = m_extradataSize ? 2 : 1;
    if (xioctl(m_fd, VIDIOC_DQBUF, &b) < 0)
        return false;
    out.index = int(b.index);
    out.timestampUs = int64_t(b.timestamp.tv_sec) * 1000000 + b.timestamp.tv_usec;
    out.last = b.flags & V4L2_BUF_FLAG_LAST;
    if (plane.bytesused == 0) {   // пустой (без кадра) — сразу обратно
        queueOutput(out.index);
        return out.last ? true : takeFrame(out);
    }
    return true;
}

bool VenusDecoder::returnFrame(int index)
{
    return queueOutput(index);
}

bool VenusDecoder::sizeChanged()
{
    v4l2_event e{};
    bool changed = false;
    while (xioctl(m_fd, VIDIOC_DQEVENT, &e) == 0) {
        fprintf(stderr, "venus-dec: событие 0x%x\n", e.type);
        changed |= e.type == kEventInsufficient || e.type == V4L2_EVENT_SOURCE_CHANGE;
    }
    return changed;
}

bool VenusDecoder::flush()
{
    // перемотка: остановить очереди (драйвер возвращает все буферы) и запустить снова
    for (uint32_t type : {kIn, kOut}) {
        uint32_t t = type;
        xioctl(m_fd, VIDIOC_STREAMOFF, &t);
    }
    for (uint32_t type : {kIn, kOut}) {
        uint32_t t = type;
        if (xioctl(m_fd, VIDIOC_STREAMON, &t) < 0)
            return false;
    }
    for (size_t i = 0; i < m_outputs.size(); ++i)
        queueOutput(int(i));
    return true;
}

bool VenusDecoder::stop()
{
    v4l2_decoder_cmd c{};
    c.cmd = V4L2_DEC_CMD_STOP;
    if (xioctl(m_fd, VIDIOC_DECODER_CMD, &c) < 0) {
        fprintf(stderr, "venus-dec: стоп: %s\n", strerror(errno));
        return false;
    }
    return true;
}

void VenusDecoder::close()
{
    if (m_fd < 0)
        return;
    if (m_streaming) {
        for (uint32_t type : {kIn, kOut}) {
            uint32_t t = type;
            xioctl(m_fd, VIDIOC_STREAMOFF, &t);
        }
        m_streaming = false;
    }
    ::close(m_fd);
    m_fd = -1;
}
