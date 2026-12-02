// НаомиФон — аппаратный видеодекодер Qualcomm Venus через V4L2 (/dev/video/venus_dec), без Android.
// Как у кодера (venus_encoder.h): буферы — только USERPTR, и это номер dma-buf (planes[].reserved[0]); их выделяет
// вызывающий (gralloc_buffer.h). Вход — H.264/HEVC Annex B, один кадр (AU) на буфер; выход — NV12 линейный, раскладка
// та же, что у входа кодера (строка и строки яркости кратны 512, цветности — 256): кадр декодера годится кодеру как
// есть. Разведка 23.11.2026 (docs/POPKATV.md): выход NV12 / NV12 UBWC (Q128) / 10 бит; кадров на выходе — не меньше 14.
// Поток вызовов: open(w, h) → layout(), minOutputs() → start(входы, выходы) → decode / takeFrame / returnFrame.
#pragma once

#include "venus_encoder.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class VenusDecoder
{
public:
    using Buffer = VenusEncoder::Buffer;
    using Layout = VenusEncoder::Layout;
    struct Frame {
        int index = -1;              // выходной буфер с кадром; вернуть — returnFrame(index)
        int64_t timestampUs = 0;     // тот, что дан decode()
        bool last = false;           // последний после stop()
    };

    ~VenusDecoder();
    // размер — из SPS (caps разборщика): кадров другого размера драйвер не ждёт
    bool open(int width, int height, bool hevc = false);
    const Layout &layout() const { return m_layout; }
    size_t bitstreamBufferSize() const { return m_bitstreamSize; }
    int minOutputs() const { return m_minOutputs; }
    // у выхода вторая плоскость — служебные данные драйвера (16 КиБ): свой буфер на каждый кадр
    size_t extradataSize() const { return m_extradataSize; }
    bool start(const std::vector<Buffer> &inputs, const std::vector<Buffer> &outputs,
               const std::vector<Buffer> &extradata);
    bool decode(int input, size_t bytes, int64_t timestampUs);   // сжатый кадр уже в inputs[input]
    int takeFreeInput();                                          // вход, который декодер прочёл; −1 — нет
    bool takeFrame(Frame &out);                                   // готовый кадр, если есть (не ждёт)
    bool returnFrame(int index);                                  // кадр больше не нужен — декодеру снова
    bool sizeChanged();                                           // пришло событие «другие размеры» (тогда — заново)
    bool flush();                                                 // перемотка: всё в очередях — прочь
    bool stop();                                                  // конец потока: выдать всё (последний — Frame::last)
    int pollFd() const { return m_fd; }
    void close();

private:
    bool queueOutput(int index);
    int m_fd = -1;
    bool m_hevc = false;
    Layout m_layout;
    size_t m_bitstreamSize = 0;
    int m_minOutputs = 0;
    size_t m_extradataSize = 0;
    std::vector<Buffer> m_inputs, m_outputs, m_extradata;
    bool m_streaming = false;
};
