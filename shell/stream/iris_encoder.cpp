// V4L2 M2M implementation of the existing stream encoder interface on Nura.
#include "venus_encoder.h"
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <cerrno>

namespace {
constexpr uint32_t raw = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
constexpr uint32_t compressed = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
int call(int fd, unsigned long op, void *arg) {
    int r;
    do r = ioctl(fd, op, arg); while (r < 0 && errno == EINTR);
    if (r < 0 && errno != EAGAIN) fprintf(stderr, "iris: ioctl %#lx: %s\n", op, strerror(errno));
    return r;
}
int encoder() {
    for (int i=0; i<64; ++i) {
        char path[96], name[64]{};
        snprintf(path,sizeof path,"/sys/class/video4linux/video%d/name",i);
        FILE *f = fopen(path,"r");
        if (!f) continue;
        bool match = fgets(name,sizeof name,f) && !strcmp(name,"qcom-iris-encoder\n");
        fclose(f);
        if (match) {
            snprintf(path,sizeof path,"/dev/video%d",i);
            return open(path,O_RDWR|O_CLOEXEC|O_NONBLOCK);
        }
    }
    return -1;
}
}
VenusEncoder::~VenusEncoder() { close(); }
VenusEncoder::Layout VenusEncoder::nv12Layout(int w,int h)
{
    int stride = (w+127)&~127, rows = (h+31)&~31;
    return {stride,rows,rows/2,size_t(stride)*rows*3/2};
}
bool VenusEncoder::setControl(uint32_t id,int32_t value,const char *name)
{
    v4l2_control ctrl{id,value};
    if (call(m_fd,VIDIOC_S_CTRL,&ctrl)==0) return true;
    fprintf(stderr,"iris: rejected %s=%d\n",name,value);
    return false;
}
bool VenusEncoder::open(const Settings &s)
{
    close();
    m_fd = encoder();
    if (m_fd<0) return false;
    m_settings = s;
    m_layout = nv12Layout(s.width,s.height);
    for (uint32_t type : {compressed,raw}) {
        v4l2_format fmt{};
        fmt.type = type;
        auto &p = fmt.fmt.pix_mp;
        p.width = s.width;
        p.height = s.height;
        p.num_planes = 1;
        const uint32_t code = type == raw ? V4L2_PIX_FMT_NV12 :
                (s.hevc ? V4L2_PIX_FMT_HEVC : V4L2_PIX_FMT_H264);
        p.pixelformat = code;
        if (call(m_fd,VIDIOC_S_FMT,&fmt)<0 || p.pixelformat != code) return false;
        if (type == compressed) m_packetSize = p.plane_fmt[0].sizeimage;
        else if (int(p.plane_fmt[0].bytesperline) != m_layout.stride || int(p.height) != m_layout.yScan)
            return false;
    }
    for (uint32_t type : {raw,compressed}) {
        v4l2_streamparm p{};
        p.type = type;
        p.parm.output.timeperframe = {1,unsigned(s.fps)};
        if (call(m_fd,VIDIOC_S_PARM,&p)<0) return false;
    }
    if (!setControl(V4L2_CID_MPEG_VIDEO_BITRATE_MODE,V4L2_MPEG_VIDEO_BITRATE_MODE_VBR,"VBR")
        || !setBitrate(s.bitrate) || !setControl(V4L2_CID_MPEG_VIDEO_GOP_SIZE,65535,"GOP")) return false;
    if (s.hevc) {
        constexpr uint32_t savings = V4L2_CID_USER_BASE + 0x10f1;
        v4l2_queryctrl q{};
        q.id = savings;
        const bool patched = ioctl(m_fd,VIDIOC_QUERYCTRL,&q)==0;
        if (!patched) fprintf(stderr,"iris: legacy profile workaround, no savings or forced IDR\n");
        if (!setControl(V4L2_CID_MPEG_VIDEO_HEVC_PROFILE,patched ? 0 : 1,"Main")
            || !setControl(V4L2_CID_MPEG_VIDEO_HEVC_LEVEL,V4L2_MPEG_VIDEO_HEVC_LEVEL_5_2,"5.2")
            || (patched && !setControl(savings,0,"bitrate savings"))) return false;
    }
    if (s.lowLatency) {
        // своя настройка ядра (правка 0035): кадр сжимается в одну ступень — как Android делает для малой задержки.
        // Ядро без правки — настройки нет, кодер идёт как раньше (две ступени)
        constexpr uint32_t lowLatency = V4L2_CID_USER_BASE + 0x10f2;
        v4l2_queryctrl q{};
        q.id = lowLatency;
        if (ioctl(m_fd,VIDIOC_QUERYCTRL,&q)!=0) fprintf(stderr,"iris: no low latency control in this kernel\n");
        else if (!setControl(lowLatency,1,"low latency")) return false;
    }
    for (const auto &[id,value] : s.extra)
        if (!setControl(id,value,"extra")) return false;
    if (s.maxQp && !setControl(s.hevc ? V4L2_CID_MPEG_VIDEO_HEVC_MAX_QP :
                              V4L2_CID_MPEG_VIDEO_H264_MAX_QP,s.maxQp,"QP")) return false;
    // Пол квантования: без него кодер на лёгком кадре уходит в QP около 1 (почти без потерь), а следующий кадр со
    // сдвигом не на 8 пикселей сжимает в 300–480 КБ — пересылает собственный шум сжатия (docs/DESKTOP.md, «Большие
    // кадры при движении окна», 14 декабря 2026). Ядро настройку не знает — кодер идёт как раньше
    if (s.minQp && !setControl(s.hevc ? V4L2_CID_MPEG_VIDEO_HEVC_MIN_QP : V4L2_CID_MPEG_VIDEO_H264_MIN_QP,
                               std::min(s.minQp, s.maxQp ? s.maxQp : 51), "min QP"))
        fprintf(stderr, "iris: no min QP control, frames may be large\n");
    v4l2_selection sel{};
    sel.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
    sel.target = V4L2_SEL_TGT_CROP;
    sel.r.width = s.width;
    sel.r.height = s.height;
    return call(m_fd,VIDIOC_S_SELECTION,&sel)==0;
}
bool VenusEncoder::start(const std::vector<Buffer> &inputs,const std::vector<Buffer> &)
{
    m_inputs = inputs;
    for (uint32_t type : {raw,compressed}) {
        v4l2_requestbuffers r{};
        r.type = type;
        r.memory = type == raw ? V4L2_MEMORY_DMABUF : V4L2_MEMORY_MMAP;
        r.count = type == raw ? inputs.size() : 6;
        if (call(m_fd,VIDIOC_REQBUFS,&r)<0 || r.count < (type == raw ? inputs.size() : 2)) return false;
        if (type == raw) continue;
        for (unsigned i=0; i<r.count; ++i) {
            v4l2_plane plane{};
            v4l2_buffer b{};
            b.type = type; b.memory = r.memory; b.index = i; b.length = 1; b.m.planes = &plane;
            if (call(m_fd,VIDIOC_QUERYBUF,&b)<0) return false;
            void *ptr = mmap(nullptr,plane.length,PROT_READ|PROT_WRITE,MAP_SHARED,m_fd,plane.m.mem_offset);
            if (ptr==MAP_FAILED) return false;
            m_outputs.push_back({-1,plane.length,ptr});
        }
    }
    // Apply savings on CAPTURE before OUTPUT starts the firmware.
    for (uint32_t type : {compressed,raw})
        if (call(m_fd,VIDIOC_STREAMON,&type)<0) return false;
    m_streaming = true;
    for (size_t i=0; i<m_outputs.size(); ++i) if (!queueOutput(i)) return false;
    return true;
}
bool VenusEncoder::queueOutput(int index)
{
    v4l2_plane p{};
    v4l2_buffer b{};
    b.type=compressed; b.memory=V4L2_MEMORY_MMAP; b.index=index; b.length=1; b.m.planes=&p;
    return call(m_fd,VIDIOC_QBUF,&b)==0;
}
bool VenusEncoder::encode(int index,int64_t us)
{
    v4l2_plane p{};
    p.m.fd = m_inputs.at(index).fd;
    p.length = m_inputs[index].size;
    p.bytesused = m_layout.size;
    v4l2_buffer b{};
    b.type=raw; b.memory=V4L2_MEMORY_DMABUF; b.index=index; b.length=1; b.m.planes=&p;
    b.timestamp.tv_sec=us/1000000; b.timestamp.tv_usec=us%1000000;
    return call(m_fd,VIDIOC_QBUF,&b)==0;
}
int VenusEncoder::takeFreeInput()
{
    v4l2_plane p{};
    v4l2_buffer b{};
    b.type=raw; b.memory=V4L2_MEMORY_DMABUF; b.length=1; b.m.planes=&p;
    return call(m_fd,VIDIOC_DQBUF,&b)<0 ? -1 : int(b.index);
}
bool VenusEncoder::takePacket(Packet &packet)
{
    v4l2_plane p{};
    v4l2_buffer b{};
    b.type=compressed; b.memory=V4L2_MEMORY_MMAP; b.length=1; b.m.planes=&p;
    if (call(m_fd,VIDIOC_DQBUF,&b)<0) return false;
    const auto &buf=m_outputs.at(b.index);
    packet.timestampUs=int64_t(b.timestamp.tv_sec)*1000000+b.timestamp.tv_usec;
    packet.key=b.flags & V4L2_BUF_FLAG_KEYFRAME;
    packet.data.clear();
    if (!(b.flags & V4L2_BUF_FLAG_ERROR) && p.bytesused<=buf.size && p.bytesused>p.data_offset) {
        auto data=static_cast<const uint8_t *>(buf.map);
        packet.data.assign(data+p.data_offset,data+p.bytesused);
    }
    return queueOutput(b.index);
}
bool VenusEncoder::setOperatingRate(int) { return false; }
bool VenusEncoder::setBitrate(int bps) { return setControl(V4L2_CID_MPEG_VIDEO_BITRATE,bps,"bitrate"); }
bool VenusEncoder::requestKeyFrame() { return setControl(V4L2_CID_MPEG_VIDEO_FORCE_KEY_FRAME,1,"IDR"); }
void VenusEncoder::close()
{
    if (m_streaming)
        for (uint32_t type : {raw,compressed}) call(m_fd,VIDIOC_STREAMOFF,&type);
    m_streaming=false;
    for (const auto &b : m_outputs) munmap(const_cast<void *>(b.map),b.size);
    m_outputs.clear();
    m_inputs.clear();
    if (m_fd>=0) ::close(m_fd);
    m_fd=-1;
}
bool VenusEncoder::hasKeyNal(const std::vector<uint8_t> &d, bool hevc)
{
    for (size_t i = 0; i + 3 < d.size(); ++i) {
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) {
            const uint8_t h = d[i + 3];
            const int type = hevc ? (h >> 1) & 0x3f : h & 0x1f;
            if (hevc ? (type >= 16 && type <= 21) || type == 32 || type == 33 || type == 34
                     : type == 5 || type == 7 || type == 8)
                return true;
            i += 2;
        }
    }
    return false;
}
